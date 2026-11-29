#ifndef BONGOCAT_CONTROL_H
#define BONGOCAT_CONTROL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/poll.h>

#define CONTROL_MAX_CLIENTS     16
#define CONTROL_MAX_SUBSCRIBERS 8
#define CONTROL_REPLY_MAX       8192  // One framed reply or push
#define CONTROL_DETAIL_MAX      (CONTROL_REPLY_MAX - 4)
#define INSTANCE_LOCKED         (-2)

// Single-instance lock in $XDG_RUNTIME_DIR. Returns 0, INSTANCE_LOCKED while
// another instance holds it, or -1 with errno set.
int instance_lock(void);
void instance_unlock(void);

// Same-user control socket; requires the instance lock.
int control_start(void);
void control_cleanup(void);
// Fills fds with the listening socket, connected clients and subscribers;
// returns the count.
size_t control_pollfds(struct pollfd *fds, size_t capacity);
// Accepts clients and answers complete requests. handler writes a reply and
// returns 0 on success. A successful "subscribe" keeps its client as a
// subscriber. Also drops subscribers that hung up and flushes pending pushes.
void control_process(int (*handler)(const char *request, char *reply,
                                    size_t size));
// Pushes state to every subscriber unless it equals the previous push.
void control_publish(const char *state);
bool control_has_subscribers(void);
// Monotonic microsecond time a waiting client times out, or 0.
int64_t control_deadline(void);

// Client side: sends request to the running instance and prints the reply.
// Returns 0 on success, 1 on failure, 2 when no instance is running.
int control_request(const char *request);
// Client side: subscribes and prints every state until the instance closes
// the stream (0), or fails (1).
int control_subscribe(void);

#endif  // BONGOCAT_CONTROL_H
