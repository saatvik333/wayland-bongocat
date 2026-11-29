#define _GNU_SOURCE
#include "core/control.h"

#include "utils/clock.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#define CLIENT_TIMEOUT_US 1000000

static int lock_fd = -1;
static int server = -1;
static char socket_path[sizeof(((struct sockaddr_un *)0)->sun_path)];
static struct {
  int fd;
  int64_t deadline;
} clients[CONTROL_MAX_CLIENTS];
// Clients that asked for state pushes; pending means the newest push has not
// been sent yet.
static struct {
  int fd;
  bool pending;
} subscribers[CONTROL_MAX_SUBSCRIBERS];
static char latest[CONTROL_REPLY_MAX];  // Newest push, framed; "" before one

// $XDG_RUNTIME_DIR/bongocat.SUFFIX, refusing a runtime directory that other
// users could write; /tmp/bongocat-UID.SUFFIX without one.
static int runtime_path(char *buffer, size_t size, const char *suffix) {
  const char *runtime = getenv("XDG_RUNTIME_DIR");
  int length;
  if (runtime && runtime[0]) {
    struct stat st;
    if (stat(runtime, &st) < 0 || !S_ISDIR(st.st_mode) ||
        st.st_uid != getuid() || (st.st_mode & 0022)) {
      errno = EPERM;
      return -1;
    }
    length = snprintf(buffer, size, "%s/bongocat.%s", runtime, suffix);
  } else {
    length = snprintf(buffer, size, "/tmp/bongocat-%lu.%s",
                      (unsigned long)getuid(), suffix);
  }
  if (length < 0 || (size_t)length >= size) {
    errno = ENAMETOOLONG;
    return -1;
  }
  return 0;
}

int instance_lock(void) {
  char filename[PATH_MAX];
  if (runtime_path(filename, sizeof(filename), "pid") < 0) {
    return -1;
  }
  int fd = open(filename, O_CREAT | O_RDWR | O_NOFOLLOW | O_CLOEXEC, 0600);
  if (fd < 0) {
    return -1;
  }
  struct stat st;
  if (fstat(fd, &st) < 0 || !S_ISREG(st.st_mode) || st.st_uid != getuid() ||
      st.st_nlink != 1 || (st.st_mode & 0077)) {
    close(fd);
    errno = EPERM;
    return -1;
  }
  if (flock(fd, LOCK_EX | LOCK_NB) < 0) {
    int saved = errno;
    close(fd);
    errno = saved;
    return saved == EWOULDBLOCK ? INSTANCE_LOCKED : -1;
  }
  char pid[32];
  int length = snprintf(pid, sizeof(pid), "%ld\n", (long)getpid());
  if (ftruncate(fd, 0) < 0 || pwrite(fd, pid, (size_t)length, 0) != length) {
    close(fd);
    return -1;
  }
  lock_fd = fd;
  return 0;
}

void instance_unlock(void) {
  if (lock_fd >= 0) {
    // Keep the inode: truncating avoids an unlink race with a new instance.
    if (ftruncate(lock_fd, 0) < 0) {
      // Nothing to do; the lock is released on close regardless.
    }
    close(lock_fd);
  }
  lock_fd = -1;
}

static bool same_user(int fd) {
  struct ucred peer;
  socklen_t size = sizeof(peer);
  return getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &peer, &size) == 0 &&
         peer.uid == getuid();
}

int control_start(void) {
  if (lock_fd < 0 ||
      runtime_path(socket_path, sizeof(socket_path), "sock") < 0) {
    return -1;
  }
  // The lock guarantees a stale socket belongs to a dead instance.
  struct stat st;
  if (lstat(socket_path, &st) == 0) {
    if (!S_ISSOCK(st.st_mode) || st.st_uid != getuid()) {
      errno = EPERM;
      return -1;
    }
    if (unlink(socket_path) < 0) {
      return -1;
    }
  } else if (errno != ENOENT) {
    return -1;
  }
  server = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
  if (server < 0) {
    return -1;
  }
  struct sockaddr_un address = {.sun_family = AF_UNIX};
  memcpy(address.sun_path, socket_path, strlen(socket_path) + 1);
  mode_t old = umask(0077);
  int result = bind(server, (struct sockaddr *)&address, sizeof(address));
  umask(old);
  if (result < 0 || listen(server, CONTROL_MAX_CLIENTS) < 0) {
    close(server);
    server = -1;
    return -1;
  }
  for (size_t i = 0; i < CONTROL_MAX_CLIENTS; i++) {
    clients[i].fd = -1;
  }
  for (size_t i = 0; i < CONTROL_MAX_SUBSCRIBERS; i++) {
    subscribers[i].fd = -1;
  }
  latest[0] = '\0';
  return 0;
}

static void accept_clients(void) {
  for (;;) {
    int fd = accept4(server, NULL, NULL, SOCK_CLOEXEC | SOCK_NONBLOCK);
    if (fd < 0) {
      return;
    }
    bool stored = false;
    for (size_t i = 0; !stored && same_user(fd) && i < CONTROL_MAX_CLIENTS;
         i++) {
      if (clients[i].fd < 0) {
        clients[i].fd = fd;
        clients[i].deadline = monotonic_us() + CLIENT_TIMEOUT_US;
        stored = true;
      }
    }
    if (!stored) {
      close(fd);
    }
  }
}

static void drop_subscriber(size_t i) {
  close(subscribers[i].fd);
  subscribers[i].fd = -1;
  subscribers[i].pending = false;
}

// A slow subscriber skips intermediate states: only the newest is kept.
static void flush_subscriber(size_t i) {
  if (subscribers[i].fd < 0 || !subscribers[i].pending) {
    return;
  }
  if (send(subscribers[i].fd, latest, strlen(latest),
           MSG_DONTWAIT | MSG_NOSIGNAL) >= 0) {
    subscribers[i].pending = false;
  } else if (errno != EAGAIN && errno != EINTR) {
    drop_subscriber(i);
  }
}

// Subscribers never send after subscribing: readable means hung up or
// misbehaving.
static void service_subscribers(void) {
  for (size_t i = 0; i < CONTROL_MAX_SUBSCRIBERS; i++) {
    if (subscribers[i].fd < 0) {
      continue;
    }
    char byte;
    if (recv(subscribers[i].fd, &byte, 1, MSG_DONTWAIT) >= 0 ||
        (errno != EAGAIN && errno != EINTR)) {
      drop_subscriber(i);
      continue;
    }
    flush_subscriber(i);
  }
}

static int free_subscriber(void) {
  for (int i = 0; i < CONTROL_MAX_SUBSCRIBERS; i++) {
    if (subscribers[i].fd < 0) {
      return i;
    }
  }
  return -1;
}

void control_process(int (*handler)(const char *request, char *reply,
                                    size_t size)) {
  if (server < 0) {
    return;
  }
  accept_clients();
  service_subscribers();
  for (size_t i = 0; i < CONTROL_MAX_CLIENTS; i++) {
    int fd = clients[i].fd;
    if (fd < 0) {
      continue;
    }
    char request[64];
    ssize_t length =
        recv(fd, request, sizeof(request), MSG_DONTWAIT | MSG_TRUNC);
    if (length < 0 && (errno == EAGAIN || errno == EINTR) &&
        monotonic_us() < clients[i].deadline) {
      continue;
    }
    clients[i].fd = -1;
    // Requests are short NUL-free strings; anything else is dropped.
    if (length <= 0 || (size_t)length >= sizeof(request) ||
        memchr(request, '\0', (size_t)length)) {
      close(fd);
      continue;
    }
    request[length] = '\0';
    bool subscribe = strcmp(request, "subscribe") == 0;
    int slot = subscribe ? free_subscriber() : -1;
    char detail[CONTROL_DETAIL_MAX];
    int status = 1;
    if (subscribe && slot < 0) {
      snprintf(detail, sizeof(detail), "too many subscribers");
    } else {
      status = handler(request, detail, sizeof(detail));
    }
    char response[CONTROL_REPLY_MAX];
    snprintf(response, sizeof(response), "%d %s", status, detail);
    bool sent = send(fd, response, strlen(response), MSG_NOSIGNAL) >= 0;
    if (sent && subscribe && slot >= 0 && status == 0) {
      // The reply is the current state: record it so the next push to this
      // subscriber is a change, and tell the others if it is one.
      control_publish(detail);
      subscribers[slot].fd = fd;
      subscribers[slot].pending = false;
    } else {
      close(fd);
    }
  }
}

void control_publish(const char *state) {
  char framed[CONTROL_REPLY_MAX];
  int length = snprintf(framed, sizeof(framed), "0 %s", state);
  if (length < 0 || (size_t)length >= sizeof(framed) ||
      strcmp(framed, latest) == 0) {
    return;
  }
  memcpy(latest, framed, (size_t)length + 1);
  for (size_t i = 0; i < CONTROL_MAX_SUBSCRIBERS; i++) {
    subscribers[i].pending = subscribers[i].fd >= 0;
    flush_subscriber(i);
  }
}

bool control_has_subscribers(void) {
  for (size_t i = 0; server >= 0 && i < CONTROL_MAX_SUBSCRIBERS; i++) {
    if (subscribers[i].fd >= 0) {
      return true;
    }
  }
  return false;
}

size_t control_pollfds(struct pollfd *fds, size_t capacity) {
  size_t count = 0;
  if (server < 0) {
    return 0;
  }
  if (count < capacity) {
    fds[count++] = (struct pollfd){.fd = server, .events = POLLIN};
  }
  for (size_t i = 0; i < CONTROL_MAX_CLIENTS && count < capacity; i++) {
    if (clients[i].fd >= 0) {
      fds[count++] = (struct pollfd){.fd = clients[i].fd, .events = POLLIN};
    }
  }
  for (size_t i = 0; i < CONTROL_MAX_SUBSCRIBERS && count < capacity; i++) {
    if (subscribers[i].fd >= 0) {
      fds[count++] = (struct pollfd){
          .fd = subscribers[i].fd,
          .events = (short)(POLLIN | (subscribers[i].pending ? POLLOUT : 0))};
    }
  }
  return count;
}

int64_t control_deadline(void) {
  int64_t deadline = 0;
  for (size_t i = 0; server >= 0 && i < CONTROL_MAX_CLIENTS; i++) {
    if (clients[i].fd >= 0 && (!deadline || clients[i].deadline < deadline)) {
      deadline = clients[i].deadline;
    }
  }
  return deadline;
}

void control_cleanup(void) {
  if (server >= 0) {
    for (size_t i = 0; i < CONTROL_MAX_CLIENTS; i++) {
      if (clients[i].fd >= 0) {
        close(clients[i].fd);
      }
    }
    // Subscribers see end-of-file and exit successfully.
    for (size_t i = 0; i < CONTROL_MAX_SUBSCRIBERS; i++) {
      if (subscribers[i].fd >= 0) {
        drop_subscriber(i);
      }
    }
    close(server);
    unlink(socket_path);
  }
  server = -1;
  latest[0] = '\0';
}

// Connects to the running instance. Returns 0, 1 on failure, or 2 when no
// instance is running.
static int connect_instance(int *out) {
  char filename[sizeof(socket_path)];
  if (runtime_path(filename, sizeof(filename), "sock") < 0) {
    return 1;
  }
  // Nonblocking: a stuck instance must not hang the client in connect().
  int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
  if (fd < 0) {
    return 1;
  }
  struct sockaddr_un address = {.sun_family = AF_UNIX};
  memcpy(address.sun_path, filename, strlen(filename) + 1);
  if (connect(fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
    int saved = errno;
    close(fd);
    return saved == ENOENT || saved == ECONNREFUSED ? 2 : 1;
  }
  if (!same_user(fd)) {
    close(fd);
    return 1;
  }
  *out = fd;
  return 0;
}

int control_request(const char *request) {
  int fd;
  int result = connect_instance(&fd);
  if (result) {
    return result;
  }
  if (send(fd, request, strlen(request), MSG_NOSIGNAL) < 0) {
    close(fd);
    return 1;
  }
  struct pollfd pfd = {.fd = fd, .events = POLLIN};
  char response[CONTROL_REPLY_MAX];
  ssize_t length = poll(&pfd, 1, 1500) > 0
                       ? recv(fd, response, sizeof(response) - 1, 0)
                       : -1;
  close(fd);
  if (length <= 2) {
    return 1;
  }
  response[length] = '\0';
  printf("%s\n", response + 2);
  return response[0] == '0' && response[1] == ' ' ? 0 : 1;
}

int control_subscribe(void) {
  int fd;
  if (connect_instance(&fd) != 0) {
    return 1;
  }
  if (send(fd, "subscribe", strlen("subscribe"), MSG_NOSIGNAL) < 0) {
    close(fd);
    return 1;
  }
  int result = 0;
  char frame[CONTROL_REPLY_MAX];
  for (;;) {
    struct pollfd pfd = {.fd = fd, .events = POLLIN};
    if (poll(&pfd, 1, -1) < 0) {
      if (errno == EINTR) {
        continue;
      }
      result = 1;
      break;
    }
    ssize_t length = recv(fd, frame, sizeof(frame) - 1, 0);
    if (length < 0 && (errno == EAGAIN || errno == EINTR)) {
      continue;
    }
    if (length <= 0) {
      result = length < 0;  // End of file: the instance stopped
      break;
    }
    frame[length] = '\0';
    if (length < 2 || frame[0] != '0' || frame[1] != ' ') {
      fprintf(stderr, "%s\n", length > 2 ? frame + 2 : frame);
      result = 1;
      break;
    }
    printf("%s\n", frame + 2);
    fflush(stdout);
  }
  close(fd);
  return result;
}
