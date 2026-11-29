#include "graphics/paw_frame.h"
#include "test_helpers.h"

#include <linux/input-event-codes.h>

int main(void) {
  int idle = ART_BOTH_UP;
  TEST_ASSERT(frame_from_paw_state(false, false, idle) == idle);
  TEST_ASSERT(frame_from_paw_state(true, false, idle) == ART_LEFT_DOWN);
  TEST_ASSERT(frame_from_paw_state(false, true, idle) == ART_RIGHT_DOWN);
  TEST_ASSERT(frame_from_paw_state(true, true, idle) == ART_BOTH_DOWN);
  TEST_ASSERT(frame_from_paw_state(false, false, ART_SLEEPING) == ART_SLEEPING);

  // Keyboard halves: the left side of a QWERTY board plays the left paw.
  TEST_ASSERT(paw_for_code(KEY_A) == PAW_LEFT);
  TEST_ASSERT(paw_for_code(KEY_LEFTSHIFT) == PAW_LEFT);
  TEST_ASSERT(paw_for_code(KEY_L) == PAW_RIGHT);
  TEST_ASSERT(paw_for_code(KEY_ENTER) == PAW_RIGHT);
  // Mouse and gamepad buttons follow their side; centre buttons play both.
  TEST_ASSERT(paw_for_code(BTN_LEFT) == PAW_LEFT);
  TEST_ASSERT(paw_for_code(BTN_RIGHT) == PAW_RIGHT);
  TEST_ASSERT(paw_for_code(BTN_MIDDLE) == PAW_BOTH);
  TEST_ASSERT(paw_for_code(BTN_SOUTH) == PAW_RIGHT);
  TEST_ASSERT(paw_for_code(BTN_DPAD_UP) == PAW_LEFT);
  TEST_ASSERT(paw_for_code(BTN_MODE) == PAW_BOTH);

  TEST_ASSERT(input_source_for_code(KEY_A) == SOURCE_KEYBOARD);
  TEST_ASSERT(input_source_for_code(KEY_VOLUMEUP) == SOURCE_KEYBOARD);
  TEST_ASSERT(input_source_for_code(KEY_OK) == SOURCE_KEYBOARD);
  TEST_ASSERT(input_source_for_code(BTN_LEFT) == SOURCE_MOUSE);
  TEST_ASSERT(input_source_for_code(BTN_SOUTH) == SOURCE_GAMEPAD);
  // Touches and tool changes are not presses.
  TEST_ASSERT(input_source_for_code(BTN_TOUCH) == 0);
  TEST_ASSERT(input_source_for_code(BTN_TOOL_FINGER) == 0);

  TEST_ASSERT(paw_apply_mirror(PAW_LEFT, false) == PAW_LEFT);
  TEST_ASSERT(paw_apply_mirror(PAW_LEFT, true) == PAW_RIGHT);
  TEST_ASSERT(paw_apply_mirror(PAW_RIGHT, true) == PAW_LEFT);
  TEST_ASSERT(paw_apply_mirror(PAW_BOTH, true) == PAW_BOTH);
  return 0;
}
