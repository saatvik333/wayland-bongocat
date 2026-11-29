#ifndef BONGOCAT_PAW_FRAME_H
#define BONGOCAT_PAW_FRAME_H

// Keys and buttons map to paws; paw state maps to poses.

#include "core/bongocat.h"

#include <linux/input-event-codes.h>
#include <stdbool.h>
#include <stddef.h>

#define PAW_LEFT  1U
#define PAW_RIGHT 2U
#define PAW_BOTH  (PAW_LEFT | PAW_RIGHT)

// SOURCE_* kind of an EV_KEY code, or 0 for touch, tool and other codes
// that are not presses.
static inline unsigned input_source_for_code(unsigned code) {
  if (code > KEY_MAX || (code >= BTN_MISC && code < BTN_MOUSE) ||
      (code >= BTN_DIGI && code <= 0x14f) || code == BTN_GEAR_DOWN ||
      code == BTN_GEAR_UP) {
    return 0;
  }
  if (code >= BTN_MOUSE && code <= BTN_TASK) {
    return SOURCE_MOUSE;
  }
  if ((code >= BTN_JOYSTICK && code <= 0x12f) ||
      (code >= BTN_GAMEPAD && code <= BTN_THUMBR) ||
      (code >= BTN_DPAD_UP && code <= BTN_DPAD_RIGHT) ||
      (code >= BTN_TRIGGER_HAPPY1 && code <= BTN_TRIGGER_HAPPY40)) {
    return SOURCE_GAMEPAD;
  }
  return SOURCE_KEYBOARD;
}

// The left keyboard half, left mouse buttons and the gamepad's left side
// play the left paw.
static inline unsigned paw_for_code(unsigned code) {
  switch (code) {
  case BTN_LEFT:
  case BTN_SIDE:
  case BTN_BACK:
  case BTN_DPAD_UP:
  case BTN_DPAD_DOWN:
  case BTN_DPAD_LEFT:
  case BTN_DPAD_RIGHT:
  case BTN_TL:
  case BTN_TL2:
  case BTN_SELECT:
  case BTN_THUMBL:
    return PAW_LEFT;
  case BTN_RIGHT:
  case BTN_EXTRA:
  case BTN_FORWARD:
    return PAW_RIGHT;
  case BTN_MIDDLE:
  case BTN_TASK:
  case BTN_MODE:
    return PAW_BOTH;
  default:
    break;
  }
  static const unsigned left_keys[] = {
      1,  2,  3,  4,  5,  6,  7,  15, 16, 17, 18, 19, 20, 29,  30,
      31, 32, 33, 34, 41, 42, 44, 45, 46, 47, 48, 56, 58, 125,
  };
  for (size_t i = 0; i < sizeof(left_keys) / sizeof(left_keys[0]); i++) {
    if (code == left_keys[i]) {
      return PAW_LEFT;
    }
  }
  return PAW_RIGHT;
}

static inline unsigned paw_apply_mirror(unsigned paws, bool mirror) {
  if (!mirror) {
    return paws;
  }
  return ((paws & PAW_LEFT) ? PAW_RIGHT : 0U) |
         ((paws & PAW_RIGHT) ? PAW_LEFT : 0U);
}

static inline int frame_from_paw_state(bool left_live, bool right_live,
                                       int idle_frame) {
  if (left_live && right_live) {
    return ART_BOTH_DOWN;
  }
  if (left_live) {
    return ART_LEFT_DOWN;
  }
  if (right_live) {
    return ART_RIGHT_DOWN;
  }
  return idle_frame;
}

#endif  // BONGOCAT_PAW_FRAME_H
