#define _GNU_SOURCE
#include "config/config.h"
#include "config/config_watcher.h"
#include "core/bongocat.h"
#include "core/control.h"
#include "graphics/animation.h"
#include "graphics/paw_frame.h"
#include "platform/input.h"
#include "platform/niri.h"
#include "platform/wayland.h"
#include "utils/clock.h"
#include "utils/error.h"
#include "utils/json.h"

#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/poll.h>
#include <sys/timerfd.h>
#include <time.h>
#include <unistd.h>

#define INPUT_RETRY_US 5000000  // Minimum interval between helper starts
#define TOGGLE_WAIT_US 2000000  // How long --toggle waits for a stopping cat
#define TOGGLE_POLL_US 50000

static volatile sig_atomic_t running = 1;
static int signal_fd = -1;
static int sleep_fd = -1;
static config_t config;
static config_watcher_t watcher;  // Inactive unless --watch-config
static char *config_path;         // NULL while running on defaults
static const char *monitor_override;
static bool hidden, paused;
static bool scheduled_sleep;
static int64_t input_retry_at;

// =============================================================================
// SIGNALS, SCHEDULE AND INPUT
// =============================================================================

static void stop_signal(int signal) {
  (void)signal;
  int saved = errno;
  running = 0;
  uint64_t value = 1;
  if (write(signal_fd, &value, sizeof(value)) < 0) {
    // The flag alone still ends the loop at its next wakeup.
  }
  errno = saved;
}

static bool setup_signals(void) {
  signal_fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
  if (signal_fd < 0) {
    return false;
  }
  struct sigaction action = {.sa_handler = stop_signal};
  sigemptyset(&action.sa_mask);
  const int signals[] = {SIGTERM, SIGINT, SIGQUIT, SIGHUP};
  for (size_t i = 0; i < sizeof(signals) / sizeof(signals[0]); i++) {
    if (sigaction(signals[i], &action, NULL) < 0) {
      return false;
    }
  }
  signal(SIGPIPE, SIG_IGN);
  return true;
}

// Arms a wall-clock timer for the next sleep_begin/sleep_end. Wall-clock
// timers also fire after suspend, and clock changes cancel them.
static void update_sleep_schedule(void) {
  // time() reads a coarse clock that can lag the timerfd that just fired,
  // which would re-arm the same, already passed boundary.
  struct timespec now;
  clock_gettime(CLOCK_REALTIME, &now);
  time_t next;
  scheduled_sleep = sleep_schedule(&config, now.tv_sec, &next);
  wayland_set_sleeping(scheduled_sleep);
  struct itimerspec spec = {.it_value = {.tv_sec = next}};
  if (sleep_fd >= 0 &&
      timerfd_settime(sleep_fd, TFD_TIMER_ABSTIME | TFD_TIMER_CANCEL_ON_SET,
                      &spec, NULL) < 0) {
    bongocat_log_warning("Cannot schedule sleep: %s", strerror(errno));
  }
}

static void start_input(void) {
  input_retry_at = monotonic_us() + INPUT_RETRY_US;
  if (input_start(&config) != BONGOCAT_SUCCESS) {
    bongocat_log_warning("Input helper unavailable; retrying in 5s");
  }
}

// =============================================================================
// CONFIGURATION
// =============================================================================

static bool same_strings(char **a, int count_a, char **b, int count_b) {
  if (count_a != count_b) {
    return false;
  }
  for (int i = 0; i < count_a; i++) {
    if (strcmp(a[i], b[i]) != 0) {
      return false;
    }
  }
  return true;
}

// --monitor replaces the configured output list.
static bongocat_error_t force_monitor(config_t *settings) {
  if (!monitor_override) {
    return BONGOCAT_SUCCESS;
  }
  char *name = strdup(monitor_override);
  char **names = name ? malloc(sizeof(*names)) : NULL;
  if (!names) {
    free(name);
    return BONGOCAT_ERROR_MEMORY;
  }
  for (int i = 0; i < settings->num_monitors; i++) {
    free(settings->monitors[i]);
  }
  free((void *)settings->monitors);
  names[0] = name;
  settings->monitors = names;
  settings->num_monitors = 1;
  return BONGOCAT_SUCCESS;
}

static int reload(void) {
  // Running on defaults: a configuration may have been created since. It is
  // adopted only once it loads.
  char *found = config_path ? NULL : config_resolve_path(NULL);
  config_t next;
  if (config_load(&next, config_path ? config_path : found, true) !=
          BONGOCAT_SUCCESS ||
      force_monitor(&next) != BONGOCAT_SUCCESS ||
      animation_load_skin(next.skin_dir) != BONGOCAT_SUCCESS) {
    config_free(&next);
    free(found);
    bongocat_log_set_debug(config.enable_debug);
    bongocat_log_warning("Reload rejected; keeping current configuration");
    return 1;
  }
  if (found) {
    config_path = found;
  }
  bool input_changed =
      !same_strings(next.keyboard_devices, next.num_keyboard_devices,
                    config.keyboard_devices, config.num_keyboard_devices) ||
      !same_strings(next.keyboard_names, next.num_keyboard_names,
                    config.keyboard_names, config.num_keyboard_names) ||
      next.input_sources != config.input_sources;
  config_t old = config;
  config = next;
  wayland_update_config(&config);
  update_sleep_schedule();
  if (input_changed) {
    input_stop();
    start_input();
    wayland_add_input(&(input_batch_t){0});  // Releases held paws
  }
  config_free(&old);
  bongocat_log_info("Configuration reloaded");
  return 0;
}

// =============================================================================
// CONTROL REQUESTS
// =============================================================================

static const char *json_bool(bool value) {
  return value ? "true" : "false";
}

// The running state as one JSON object. Returns false when it does not fit.
static bool describe(char *buffer, size_t size) {
  wayland_status_t view;
  wayland_status(&view);
  json_t json;
  json_init(&json, buffer, size);
  json_append(&json,
              "{\"pid\":%ld,\"hidden\":%s,\"paused\":%s,\"sleeping\":%s,"
              "\"input\":\"%s\",\"devices\":%u,\"config\":",
              (long)getpid(), json_bool(hidden), json_bool(paused),
              json_bool(scheduled_sleep || view.asleep),
              input_running() ? "connected" : "restarting",
              (unsigned)input_device_count());
  json_string(&json, config_path);
  json_append(&json, ",\"monitors\":[");
  for (size_t i = 0; i < view.num_overlays; i++) {
    json_append(&json, "%s{\"name\":", i ? "," : "");
    json_string(&json, view.overlays[i].name);
    json_append(&json, ",\"visible\":%s}", json_bool(view.overlays[i].visible));
  }
  json_append(&json, "],\"emote\":");
  json_string(&json, anim_emote_name(view.emote));
  json_append(&json, ",\"frenzy\":%s}", json_bool(view.frenzy));
  return !json.overflow;
}

// "emote NAME" and "tap PAW".
static int play(const char *request, char *reply, size_t size) {
  bool emote = strncmp(request, "emote ", 6) == 0;
  const char *value = request + (emote ? 6 : 4);
  int choice = EMOTE_NONE;
  unsigned paws = 0;
  if (emote) {
    choice = anim_emote_from_name(value);
  } else if (strcmp(value, "left") == 0) {
    paws = PAW_LEFT;
  } else if (strcmp(value, "right") == 0) {
    paws = PAW_RIGHT;
  } else if (strcmp(value, "both") == 0) {
    paws = PAW_BOTH;
  }
  if (emote ? choice == EMOTE_NONE : !paws) {
    snprintf(reply, size, "%s",
             emote ? "unknown emote; choose heart, sparkle, surprise or cheer"
                   : "unknown paw; choose left, right or both");
    return 1;
  }
  if (paused || scheduled_sleep) {
    snprintf(reply, size, "ignored: %s", paused ? "paused" : "asleep");
    return 0;
  }
  if (emote) {
    wayland_emote(choice);
  } else {
    wayland_tap(paws);
  }
  snprintf(reply, size, "ok");
  return 0;
}

static int command(const char *request, char *reply, size_t size) {
  int result = 0;
  if (strcmp(request, "stop") == 0) {
    running = 0;
  } else if (strcmp(request, "hide") == 0 || strcmp(request, "show") == 0) {
    hidden = strcmp(request, "hide") == 0;
    wayland_set_hidden(hidden);
  } else if (strcmp(request, "pause") == 0 || strcmp(request, "resume") == 0) {
    paused = strcmp(request, "pause") == 0;
    wayland_set_paused(paused);
  } else if (strcmp(request, "reload") == 0) {
    result = reload();
  } else if (strcmp(request, "status") == 0 ||
             strcmp(request, "subscribe") == 0) {
    if (describe(reply, size)) {
      return 0;
    }
    snprintf(reply, size, "status too long");
    return 1;
  } else if (strncmp(request, "emote ", 6) == 0 ||
             strncmp(request, "tap ", 4) == 0) {
    return play(request, reply, size);
  } else {
    result = 1;
  }
  snprintf(reply, size, "%s", result ? "request failed" : "ok");
  return result;
}

// =============================================================================
// EVENT LOOP
// =============================================================================

enum {
  POLL_WAYLAND,
  POLL_SIGNAL,
  POLL_INPUT,
  POLL_WATCHER,
  POLL_NIRI,
  POLL_SLEEP,
  POLL_CONTROL,  // Listening socket, clients, then subscribers
};
#define POLL_COUNT \
  (POLL_CONTROL + 1 + CONTROL_MAX_CLIENTS + CONTROL_MAX_SUBSCRIBERS)

static void earliest(int64_t *deadline, int64_t candidate) {
  if (candidate && (!*deadline || candidate < *deadline)) {
    *deadline = candidate;
  }
}

static bool due(int64_t deadline) {
  return deadline && monotonic_us() >= deadline;
}

static void drain(int fd) {
  uint64_t value;
  while (read(fd, &value, sizeof(value)) > 0) {}
}

static bongocat_error_t run(void) {
  struct pollfd fds[POLL_COUNT];
  while (running) {
    if (!input_running() && due(input_retry_at)) {
      start_input();
    }
    int64_t deadline;
    wayland_set_observed(control_has_subscribers());
    bongocat_error_t result = wayland_prepare(&fds[POLL_WAYLAND], &deadline);
    if (result != BONGOCAT_SUCCESS) {
      return result;
    }
    if (control_has_subscribers()) {
      char state[CONTROL_DETAIL_MAX];
      if (describe(state, sizeof(state))) {
        control_publish(state);
      }
    }
    earliest(&deadline, config_watcher_deadline(&watcher));
    earliest(&deadline, control_deadline());
    if (!input_running()) {
      earliest(&deadline, input_retry_at);
    }
    fds[POLL_SIGNAL] = (struct pollfd){.fd = signal_fd, .events = POLLIN};
    fds[POLL_INPUT] = (struct pollfd){.fd = input_fd(), .events = POLLIN};
    fds[POLL_WATCHER] =
        (struct pollfd){.fd = config_watcher_fd(&watcher), .events = POLLIN};
    fds[POLL_NIRI] = (struct pollfd){.fd = niri_fd(), .events = POLLIN};
    fds[POLL_SLEEP] = (struct pollfd){.fd = sleep_fd, .events = POLLIN};
    size_t controls =
        control_pollfds(&fds[POLL_CONTROL], POLL_COUNT - POLL_CONTROL);
    nfds_t count = POLL_CONTROL + controls;
    bool failed = false;
    if (poll(fds, count, poll_timeout_until(deadline, monotonic_us())) < 0) {
      failed = errno != EINTR;
      if (failed) {
        bongocat_log_error("poll: %s", strerror(errno));
      }
      for (nfds_t i = 0; i < count; i++) {
        fds[i].revents = 0;
      }
    }
    // Always pairs with the read prepared by wayland_prepare().
    result = wayland_dispatch(&fds[POLL_WAYLAND]);
    if (failed || result != BONGOCAT_SUCCESS) {
      return failed ? BONGOCAT_ERROR_WAYLAND : result;
    }
    if (fds[POLL_SIGNAL].revents) {
      drain(signal_fd);
    }
    if (fds[POLL_INPUT].revents) {
      input_batch_t batch = {0};
      input_read(&batch);
      wayland_add_input(&batch);
    }
    if ((fds[POLL_WATCHER].revents || due(config_watcher_deadline(&watcher))) &&
        config_watcher_process(&watcher)) {
      reload();
    }
    if (fds[POLL_NIRI].revents) {
      niri_poll();
    }
    if (fds[POLL_SLEEP].revents) {
      drain(sleep_fd);
      update_sleep_schedule();
    }
    bool control_ready = due(control_deadline());
    for (size_t i = 0; i < controls; i++) {
      control_ready |= fds[POLL_CONTROL + i].revents != 0;
    }
    if (control_ready) {
      control_process(command);
    }
  }
  return BONGOCAT_SUCCESS;
}

// Waits for an instance that is shutting down to release the lock.
static int lock_instance(bool wait) {
  int result = instance_lock();
  for (int64_t until = monotonic_us() + TOGGLE_WAIT_US;
       wait && result == INSTANCE_LOCKED && monotonic_us() < until;
       result = instance_lock()) {
    struct timespec delay = {.tv_nsec = (long)TOGGLE_POLL_US * 1000};
    nanosleep(&delay, NULL);
  }
  return result;
}

static bool start_application(bool watch, bool toggle) {
  if (config_load(&config, config_path, false) != BONGOCAT_SUCCESS ||
      force_monitor(&config) != BONGOCAT_SUCCESS) {
    return false;
  }
  int lock = lock_instance(toggle);
  if (lock == INSTANCE_LOCKED) {
    bongocat_log_error("bongocat is already running");
    return false;
  }
  if (lock < 0 || control_start() < 0) {
    bongocat_log_error("Cannot create runtime files: %s", strerror(errno));
    return false;
  }
  sleep_fd = timerfd_create(CLOCK_REALTIME, TFD_NONBLOCK | TFD_CLOEXEC);
  if (sleep_fd < 0 || !setup_signals()) {
    bongocat_log_error("Cannot set up signals and timers: %s", strerror(errno));
    return false;
  }
  if (watch) {
    // Without a configuration, watch where a new one belongs: the watcher
    // waits for a missing file or directory to appear.
    char *fallback = config_path ? NULL : config_default_path();
    const char *path = config_path ? config_path : fallback;
    if (!path) {
      bongocat_log_info("No configuration file to watch");
    } else if (!config_watcher_init(&watcher, path)) {
      bongocat_log_warning("Cannot watch %s; use --reload", path);
    } else if (fallback) {
      bongocat_log_info("No configuration yet; watching %s", path);
    }
    free(fallback);
  }
  if (animation_init() != BONGOCAT_SUCCESS) {
    return false;
  }
  if (config.skin_dir &&
      animation_load_skin(config.skin_dir) != BONGOCAT_SUCCESS) {
    bongocat_log_warning("Using the built-in cat");
  }
  if (wayland_init(&config) != BONGOCAT_SUCCESS) {
    return false;
  }
  update_sleep_schedule();
  start_input();
  return true;
}

static void stop_application(void) {
  control_cleanup();
  input_stop();
  niri_cleanup();
  wayland_cleanup();
  animation_cleanup();
  config_watcher_cleanup(&watcher);
  if (signal_fd >= 0) {
    close(signal_fd);
  }
  if (sleep_fd >= 0) {
    close(sleep_fd);
  }
  signal_fd = sleep_fd = -1;
  config_free(&config);
  instance_unlock();
}

static int run_application(bool watch, bool toggle) {
  bongocat_error_t result = BONGOCAT_ERROR_CONFIG;
  if (start_application(watch, toggle)) {
    result = run();
    if (result != BONGOCAT_SUCCESS) {
      bongocat_log_error("Runtime stopped: %s", bongocat_error_string(result));
    }
  }
  stop_application();
  return result == BONGOCAT_SUCCESS ? 0 : 1;
}

// =============================================================================
// COMMAND LINE
// =============================================================================

// --check-config: strictly loads the configuration and any skin it names.
// Returns nonzero when either is invalid.
static int check_config(void) {
  config_t checked;
  bool valid = config_load(&checked, config_path, true) == BONGOCAT_SUCCESS;
  printf("Config: %s (%s)\n",
         config_path ? config_path : "no file, using defaults",
         valid ? "valid" : "invalid");
  int failure = !valid;
  if (valid && checked.skin_dir) {
    bool skin = animation_load_skin(checked.skin_dir) == BONGOCAT_SUCCESS;
    animation_cleanup();
    printf("Skin: %s (%s)\n", checked.skin_dir, skin ? "valid" : "invalid");
    failure |= !skin;
  }
  config_free(&checked);
  return failure;
}

// "emote NAME" or "tap PAW" from --emote or --tap; false when too long.
static bool play_request(char *buffer, size_t size, const char *option,
                         const char *value) {
  int length = snprintf(buffer, size, "%s %s", option + 2, value);
  if (length < 0 || (size_t)length >= size) {
    fprintf(stderr, "%s: value too long\n", option);
    return false;
  }
  return true;
}

static void help(const char *program) {
  printf("Usage: %s [options]\n"
         "  -c, --config FILE    Configuration path (XDG search by default)\n"
         "  -w, --watch-config   Reload 300 ms after config changes settle\n"
         "  -m, --monitor NAME   Override configured output selection\n"
         "  -t, --toggle         Start or stop the running application\n"
         "  --hide, --show       Control visibility of every overlay\n"
         "  --pause, --resume    Display idle frame or resume input animation\n"
         "  --reload             Reload the configuration\n"
         "  --status             Print the running application's state as "
         "JSON\n"
         "  --subscribe          Print the state as JSON again on every "
         "change\n"
         "  --emote NAME         Play heart, sparkle, surprise or cheer\n"
         "  --tap PAW            Tap the left, right or both paws\n"
         "  --check-config       Strictly validate the configuration\n"
         "  --list-devices       List input devices and their settings\n"
         "  --list-monitors      List Wayland outputs, sizes and scales\n"
         "  --doctor             Check config, devices and protocols\n"
         "  -h, --help           Show help\n"
         "  -v, --version        Show version\n",
         program);
}

int main(int argc, char **argv) {
  input_privilege_init();
  if (argc > 1 && strcmp(argv[1], "--input-helper") == 0) {
    return input_helper_main(argc, argv);
  }
  const char *explicit_path = NULL;
  const char *request = NULL;
  char request_buffer[64];  // Matches the instance's request limit
  bool watch = false;
  bool toggle = false;
  bool check = false;
  bool devices = false;
  bool monitors = false;
  bool doctor = false;
  for (int i = 1; i < argc; i++) {
    const char *arg = argv[i];
    if (!strcmp(arg, "-h") || !strcmp(arg, "--help")) {
      help(argv[0]);
      return 0;
    }
    if (!strcmp(arg, "-v") || !strcmp(arg, "--version")) {
      printf("%s\n", BONGOCAT_VERSION);
      return 0;
    }
    bool config_option = !strcmp(arg, "-c") || !strcmp(arg, "--config");
    bool monitor_option = !strcmp(arg, "-m") || !strcmp(arg, "--monitor");
    if (config_option || monitor_option || !strcmp(arg, "--emote") ||
        !strcmp(arg, "--tap")) {
      if (++i >= argc) {
        fprintf(stderr, "%s requires a value\n", arg);
        return 1;
      }
      if (config_option) {
        explicit_path = argv[i];
      } else if (monitor_option) {
        monitor_override = argv[i];
      } else if (play_request(request_buffer, sizeof(request_buffer), arg,
                              argv[i])) {
        request = request_buffer;
      } else {
        return 1;
      }
    } else if (!strcmp(arg, "-w") || !strcmp(arg, "--watch-config")) {
      watch = true;
    } else if (!strcmp(arg, "-t") || !strcmp(arg, "--toggle")) {
      toggle = true;
    } else if (!strcmp(arg, "--check-config")) {
      check = true;
    } else if (!strcmp(arg, "--list-devices")) {
      devices = true;
    } else if (!strcmp(arg, "--list-monitors")) {
      monitors = true;
    } else if (!strcmp(arg, "--doctor")) {
      doctor = true;
    } else if (!strcmp(arg, "--hide") || !strcmp(arg, "--show") ||
               !strcmp(arg, "--pause") || !strcmp(arg, "--resume") ||
               !strcmp(arg, "--reload") || !strcmp(arg, "--status") ||
               !strcmp(arg, "--subscribe")) {
      request = arg + 2;
    } else {
      fprintf(stderr, "Unknown option: %s\n", arg);
      return 1;
    }
  }
  // Listing opens devices, so it runs before the input group is dropped.
  int device_failure = devices || doctor ? input_list_devices() : 0;
  input_privilege_drop();
  if (request) {
    return (strcmp(request, "subscribe") == 0 ? control_subscribe()
                                              : control_request(request)) != 0;
  }
  if (!doctor && (devices || monitors)) {
    return devices ? device_failure : wayland_list_monitors(false);
  }
  config_path = config_resolve_path(explicit_path);
  if (explicit_path && !config_path) {
    return 1;
  }
  if (check || doctor) {
    int failure = check_config();
    if (doctor) {
      failure |= device_failure | wayland_list_monitors(true);
    }
    free(config_path);
    return failure;
  }
  if (toggle) {
    int result = control_request("stop");
    if (result != 2) {
      free(config_path);
      return result;
    }
  }
  int exit_code = run_application(watch, toggle);
  free(config_path);
  return exit_code;
}
