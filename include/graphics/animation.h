#ifndef ANIMATION_H
#define ANIMATION_H

#include "config/config.h"
#include "core/bongocat.h"
#include "utils/error.h"

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

// A rasterized artwork. x, y: offset inside the cat rectangle.
typedef struct {
  uint8_t *data;  // Premultiplied BGRA, width * height pixels; NULL if empty
  int x, y, width, height;
} cached_frame_t;

// Artwork colors as 0xRRGGBB.
typedef struct {
  int cat, outline, accent, impact;
} cat_palette_t;

// What a frame cache was rasterized for; width x height is the cat rectangle.
typedef struct {
  int width, height;
  bool mirror_x, mirror_y;
  cat_palette_t palette;
} frame_key_t;

// Every artwork rasterized for one key.
typedef struct {
  cached_frame_t frames[NUM_ART];
  frame_key_t key;
  unsigned skin;  // Skin the frames were rasterized from
} frame_cache_t;

// Paw and sleep timers of one overlay. Times are monotonic microseconds.
typedef struct {
  int64_t left_until;
  int64_t right_until;
  int64_t next_test;
  int64_t last_input;
  int pose;    // ART_* pose
  int face;    // ART_* drawn over the pose, or ART_NONE
  int effect;  // ART_* drawn over the face, or ART_NONE
} anim_state_t;

// Inputs shared by every overlay for one animation step.
typedef struct {
  int64_t now;
  int64_t input_time;  // When the newest paws were pressed; 0 if unknown
  unsigned held;       // PAW_* held down, mapped for the overlay
  unsigned presses;    // Presses since the last step
  bool paused;         // Show the idle frame and ignore input
  bool sleeping;       // Scheduled sleep is active
} anim_step_t;

// Parses the embedded artwork shared by every overlay.
[[nodiscard]] bongocat_error_t animation_init(void);
void animation_cleanup(void);
// Replaces the artwork with the SVGs in dir, or the embedded set when dir is
// NULL. A directory is always re-read. On failure, logs why and keeps the
// current artwork.
[[nodiscard]] bongocat_error_t animation_load_skin(const char *dir);

void anim_reset(anim_state_t *state, const config_t *config, int64_t now);
// Applies paws (PAW_* bits, already mapped for this overlay) and selects the
// pose, face and effect. Returns the next monotonic time they may change, or 0.
int64_t anim_step(anim_state_t *state, const config_t *config, unsigned paws,
                  const anim_step_t *step);
// A random paw, for enable_hand_mapping=0.
unsigned anim_random_paw(void);

// Whether scheduled sleep is active at wall time now; *next_change receives
// the next wall time this can change.
bool sleep_schedule(const config_t *config, time_t now, time_t *next_change);

// Width of the cat rectangle per unit of height.
float animation_aspect(void);

// Rasterizes the artwork unless already cached for key and the current skin.
// *rebuilt tells whether the frames changed.
[[nodiscard]] bool frame_cache_update(frame_cache_t *cache,
                                      const frame_key_t *key, bool *rebuilt);
void frame_cache_free(frame_cache_t *cache);

// Composites a frame over dest with the cat rectangle's top-left corner at
// (x, y), clipped.
void blit_frame(uint8_t *dest, int dest_width, int dest_height,
                const cached_frame_t *frame, int x, int y);

// A WL_SHM_FORMAT_ARGB8888 pixel of color 0xRRGGBB at alpha 0-255.
uint32_t argb_premultiplied(int rgb, int alpha);

#endif  // ANIMATION_H
