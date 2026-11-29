#ifndef WAYLAND_H
#define WAYLAND_H

#include "config/config.h"
#include "core/bongocat.h"
#include "platform/input.h"
#include "utils/error.h"

#include <stdbool.h>
#include <stdint.h>
#include <sys/poll.h>

// Connects and binds globals. settings must stay valid until the next
// wayland_update_config() or wayland_cleanup().
[[nodiscard]] bongocat_error_t wayland_init(const config_t *settings);
void wayland_update_config(const config_t *settings);
void wayland_cleanup(void);

void wayland_set_hidden(bool value);
// Paused overlays show the idle frame; pausing and resuming reset timers.
void wayland_set_paused(bool value);
// Scheduled sleep shows the sleeping frame.
void wayland_set_sleeping(bool value);
// While observed, hidden overlays still wake for animation changes that
// wayland_status() reports.
void wayland_set_observed(bool value);
// Queues input from input_read(). Presses are ignored while paused; the held
// paws always replace the previous ones.
void wayland_add_input(const input_batch_t *batch);
// Presses PAW_* bits as drawn on screen, unless paused.
void wayland_tap(unsigned paws);
// Plays an EMOTE_* on every overlay.
void wayland_emote(int emote);

// What the overlays show, for status reports.
typedef struct {
  struct {
    const char *name;  // Valid until the next event-loop turn
    bool visible;
  } overlays[MAX_OUTPUTS];
  size_t num_overlays;
  bool asleep;  // Any overlay shows the sleeping cat
  bool frenzy;  // Any overlay is in a typing frenzy
  int emote;    // An EMOTE_* playing, or EMOTE_NONE
} wayland_status_t;
void wayland_status(wayland_status_t *status);

// One event-loop turn: wayland_prepare() dispatches queued events, updates and
// renders overlays, flushes, and fills pfd. *deadline receives the next
// monotonic microsecond time overlays need attention, or 0. After poll(),
// wayland_dispatch() must be called with the same pfd.
[[nodiscard]] bongocat_error_t wayland_prepare(struct pollfd *pfd,
                                               int64_t *deadline);
[[nodiscard]] bongocat_error_t wayland_dispatch(const struct pollfd *pfd);

// Prints outputs (and protocol support with doctor). Returns nonzero when
// overlays cannot be shown.
int wayland_list_monitors(bool doctor);

#endif  // WAYLAND_H
