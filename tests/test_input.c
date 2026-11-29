// Includes the implementation to exercise the helper's static functions.
#include "../src/platform/input.c"
#include "test_helpers.h"

#include <stdarg.h>
#include <sys/sysmacros.h>

// Linked with --wrap: fd 1 is a keyboard named "Test Keyboard", fd 2 a mouse.
int __wrap_ioctl(int fd, unsigned long request, ...);
int __wrap_stat(const char *path, struct stat *st);
int __wrap_ioctl(int fd, unsigned long request, ...) {
  va_list args;
  va_start(args, request);
  void *buffer = va_arg(args, void *);
  va_end(args);
  if (fd != 1 && fd != 2) {
    errno = ENODEV;
    return -1;
  }
  memset(buffer, 0, _IOC_SIZE(request));
  if (_IOC_NR(request) == _IOC_NR(EVIOCGNAME(0))) {
    snprintf(buffer, _IOC_SIZE(request), "%s",
             fd == 1 ? "Test Keyboard" : "Mouse");
  } else if (fd == 1) {
    unsigned long *bits = buffer;
    const unsigned keys[] = {KEY_A, KEY_Z, KEY_ENTER, KEY_SPACE};
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
      bits[keys[i] / BITS_PER_LONG] |= 1UL << (keys[i] % BITS_PER_LONG);
    }
  } else {
    unsigned long *bits = buffer;
    bits[BTN_LEFT / BITS_PER_LONG] |= 1UL << (BTN_LEFT % BITS_PER_LONG);
  }
  return 0;
}
int __wrap_stat(const char *path, struct stat *st) {
  if (!strcmp(path, "/dev/input/by-id/keyboard") ||
      !strcmp(path, "/dev/input/event3")) {
    *st = (struct stat){.st_mode = S_IFCHR | 0600, .st_rdev = makedev(13, 67)};
    return 0;
  }
  errno = ENOENT;
  return -1;
}

static void test_selection(void) {
  dev_t keyboard = makedev(13, 67);
  dev_t mouse = makedev(13, 68);
  const unsigned keys = SOURCE_KEYBOARD;
  // Without selectors every device of an enabled source is used.
  TEST_ASSERT(device_selected(1, keyboard, NULL, 0, NULL, 0, keys));
  TEST_ASSERT(!device_selected(2, mouse, NULL, 0, NULL, 0, keys));
  TEST_ASSERT(device_selected(2, mouse, NULL, 0, NULL, 0,
                              SOURCE_KEYBOARD | SOURCE_MOUSE));
  TEST_ASSERT(!device_selected(-1, keyboard, NULL, 0, NULL, 0, keys));
  // Paths match by device number, so links select their device only.
  char *paths[] = {"/dev/input/by-id/keyboard"};
  TEST_ASSERT(device_selected(1, keyboard, paths, 1, NULL, 0, keys));
  TEST_ASSERT(!device_selected(2, mouse, paths, 1, NULL, 0, keys));
  paths[0] = "/dev/input/missing";
  TEST_ASSERT(!device_selected(1, keyboard, paths, 1, NULL, 0, keys));
  // Names match substrings and also select other kinds of devices.
  char *names[] = {"Missing"};
  TEST_ASSERT(!device_selected(1, keyboard, NULL, 0, names, 1, keys));
  names[0] = "Keyboard";
  TEST_ASSERT(device_selected(1, keyboard, paths, 1, names, 1, keys));
  names[0] = "Mouse";
  TEST_ASSERT(device_selected(2, mouse, NULL, 0, names, 1, keys));

  unsigned number;
  TEST_ASSERT(event_node("event12", &number) && number == 12);
  TEST_ASSERT(!event_node("event", &number));
  TEST_ASSERT(!event_node("event1x", &number));
  TEST_ASSERT(!event_node("mouse0", &number));
}

static helper_t empty_helper(int socket) {
  helper_t helper = {.socket = socket, .sources = SOURCE_KEYBOARD};
  for (size_t i = 0; i < MAX_DEVICES; i++) {
    helper.devices[i].fd = -1;
  }
  return helper;
}

// A device that hangs up or fails must be closed, or poll would wake
// immediately on every iteration.
static void test_disconnect(short event) {
  int healthy[2];
  int broken[2];
  TEST_ASSERT(pipe(healthy) == 0 && pipe(broken) == 0);
  helper_t helper = empty_helper(-1);
  // Nonadjacent slots also verify the poll-index to slot mapping.
  helper.devices[2].fd = healthy[0];
  helper.devices[7].fd = broken[event == POLLERR ? 1 : 0];
  if (event == POLLERR) {
    close(broken[0]);
  } else {
    close(broken[1]);
    if (event == POLLNVAL) {
      close(broken[0]);
    }
  }
  struct pollfd pfds[MAX_DEVICES];
  int slots[MAX_DEVICES];
  nfds_t count = device_pollfds(&helper, pfds, slots);
  TEST_ASSERT(count == 2 && slots[0] == 2 && slots[1] == 7);
  TEST_ASSERT(poll(pfds, count, 0) == 1 && (pfds[1].revents & event));
  TEST_ASSERT(read_devices(&helper, pfds, slots, count));
  TEST_ASSERT(helper.devices[7].fd == -1 && helper.devices[2].fd == healthy[0]);
  count = device_pollfds(&helper, pfds, slots);
  TEST_ASSERT(count == 1 && poll(pfds, count, 20) == 0);
  close(healthy[0]);
  close(healthy[1]);
}

// Writes events to a device pipe and lets the helper read them.
static void feed(helper_t *helper, int pipe_in,
                 const struct input_event *events, size_t count) {
  TEST_ASSERT(write(pipe_in, events, count * sizeof(*events)) ==
              (ssize_t)(count * sizeof(*events)));
  struct pollfd pfds[MAX_DEVICES];
  int slots[MAX_DEVICES];
  nfds_t devices = device_pollfds(helper, pfds, slots);
  TEST_ASSERT(poll(pfds, devices, -1) == 1);
  TEST_ASSERT(read_devices(helper, pfds, slots, devices));
}

static input_message_t receive(int socket) {
  input_message_t message;
  TEST_ASSERT(recv(socket, &message, sizeof(message), MSG_DONTWAIT) ==
              sizeof(message));
  return message;
}

static void test_messages(void) {
  int sockets[2];
  int keyboard[2];
  TEST_ASSERT(socketpair(AF_UNIX, SOCK_SEQPACKET, 0, sockets) == 0);
  TEST_ASSERT(pipe(keyboard) == 0);
  helper_t helper = empty_helper(sockets[0]);
  helper.devices[3].fd = keyboard[0];
  const struct input_event press[] = {
      {.type = EV_KEY, .code = KEY_A, .value = 1},
      {.type = EV_KEY, .code = KEY_L, .value = 2}, // Repeat: ignored
      {.type = EV_KEY, .code = KEY_L, .value = 0}, // Release of no press
  };
  feed(&helper, keyboard[1], press, 3);
  input_message_t message = receive(sockets[1]);
  TEST_ASSERT(message.paws == PAW_LEFT && message.presses == 1 &&
              message.held == PAW_LEFT && message.devices == 1 &&
              message.time > 0);

  // Releasing the key reports the paw as no longer held.
  const struct input_event release = {.type = EV_KEY, .code = KEY_A};
  feed(&helper, keyboard[1], &release, 1);
  message = receive(sockets[1]);
  TEST_ASSERT(message.paws == 0 && message.held == 0);

  // Buttons of disabled sources are ignored entirely.
  const struct input_event click = {
      .type = EV_KEY, .code = BTN_LEFT, .value = 1};
  feed(&helper, keyboard[1], &click, 1);
  input_message_t ignored;
  TEST_ASSERT(recv(sockets[1], &ignored, sizeof(ignored), MSG_DONTWAIT) < 0 &&
              errno == EAGAIN);

  // After dropped events the key state is re-read; a pipe reports none.
  feed(&helper, keyboard[1], press, 1);
  TEST_ASSERT(receive(sockets[1]).held == PAW_LEFT);
  const struct input_event dropped[] = {
      {.type = EV_SYN, .code = SYN_DROPPED},
      {.type = EV_KEY, .code = KEY_L, .value = 1}, // Discarded
      {.type = EV_SYN, .code = SYN_REPORT},
  };
  feed(&helper, keyboard[1], dropped, 3);
  message = receive(sockets[1]);
  TEST_ASSERT(message.paws == 0 && message.held == 0);

  // Events read after the resync predate the snapshot and are skipped: the
  // matching release was flushed with the kernel queue.
  feed(&helper, keyboard[1], press, 1);
  TEST_ASSERT(receive(sockets[1]).held == PAW_LEFT);
  const struct input_event stale[] = {
      {.type = EV_SYN, .code = SYN_DROPPED},
      {.type = EV_SYN, .code = SYN_REPORT},
      {.type = EV_KEY, .code = KEY_A, .value = 1},
      {.type = EV_SYN, .code = SYN_REPORT},
  };
  feed(&helper, keyboard[1], stale, 4);
  message = receive(sockets[1]);
  TEST_ASSERT(message.paws == 0 && message.held == 0);

  // A d-pad hat plays the left paw while off centre, for gamepads only.
  const struct input_event hat_on = {
      .type = EV_ABS, .code = ABS_HAT0X, .value = -1};
  feed(&helper, keyboard[1], &hat_on, 1);
  input_message_t none;
  TEST_ASSERT(recv(sockets[1], &none, sizeof(none), MSG_DONTWAIT) < 0);
  helper.sources = SOURCE_GAMEPAD;
  feed(&helper, keyboard[1], &hat_on, 1);
  message = receive(sockets[1]);
  TEST_ASSERT(message.paws == PAW_LEFT && message.presses == 1 &&
              message.held == PAW_LEFT);
  const struct input_event hat_off = {.type = EV_ABS, .code = ABS_HAT0X};
  feed(&helper, keyboard[1], &hat_off, 1);
  message = receive(sockets[1]);
  TEST_ASSERT(message.paws == 0 && message.held == 0);
  helper.sources = SOURCE_KEYBOARD;

  // The renderer side accumulates batches and rejects invalid bits.
  helper_fd = sockets[1];
  helper_pid = -1;
  TEST_ASSERT(send_message(sockets[0], (input_message_t){.paws = PAW_RIGHT,
                                                         .held = PAW_RIGHT,
                                                         .presses = 2,
                                                         .devices = 1}) == 1);
  TEST_ASSERT(send_message(sockets[0], (input_message_t){.paws = PAW_LEFT,
                                                         .presses = 3,
                                                         .devices = 1}) == 1);
  TEST_ASSERT(send_message(sockets[0], (input_message_t){.paws = 4,
                                                         .held = PAW_LEFT,
                                                         .devices = 1}) == 1);
  input_batch_t batch = {0};
  input_read(&batch);
  TEST_ASSERT(batch.pressed == PAW_BOTH && batch.presses == 5 &&
              batch.held == 0 && batch.time > 0);
  TEST_ASSERT(input_device_count() == 1);
  close(sockets[0]);
  batch = (input_batch_t){0};
  input_read(&batch);
  TEST_ASSERT(batch.pressed == 0 && batch.held == 0);
  TEST_ASSERT(input_fd() == -1 && !input_running());
  close(keyboard[0]);
  close(keyboard[1]);
}

int main(void) {
  test_selection();
  test_disconnect(POLLHUP);
  test_disconnect(POLLERR);
  test_disconnect(POLLNVAL);
  test_messages();
  return 0;
}
