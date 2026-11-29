#define _POSIX_C_SOURCE 200809L
#include "graphics/animation.h"

#include "graphics/paw_frame.h"
#include "utils/error.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define SKIN_FILE_MAX (1024 * 1024)

#define NANOSVG_IMPLEMENTATION
#define NANOSVGRAST_IMPLEMENTATION
#ifdef __GNUC__
#  pragma GCC diagnostic push
#  pragma GCC diagnostic ignored "-Wshadow"
#  pragma GCC diagnostic ignored "-Wdouble-promotion"
#  pragma GCC diagnostic ignored "-Wmissing-prototypes"
#  pragma GCC diagnostic ignored "-Wstrict-prototypes"
#  pragma GCC diagnostic ignored "-Wold-style-definition"
#endif
#include <nanosvg.h>
#include <nanosvgrast.h>
#ifdef __GNUC__
#  pragma GCC diagnostic pop
#endif

// Defined in assets.S as NUL-terminated SVG documents.
extern const char ASSET_BOTH_UP[], ASSET_LEFT_DOWN[], ASSET_RIGHT_DOWN[];
extern const char ASSET_BOTH_DOWN[], ASSET_SLEEPING[], ASSET_EAR_TWITCH[];
extern const char ASSET_FACE_BLINK[], ASSET_FACE_YAWN[], ASSET_FACE_SQUINT[];
extern const char ASSET_FACE_SURPRISE[];
extern const char ASSET_EFFECT_HEART[], ASSET_EFFECT_SPARKLE[];
extern const char ASSET_EFFECT_SURPRISE[], ASSET_EFFECT_SWEAT[];

static const char *const ASSETS[NUM_ART] = {
    [ART_BOTH_UP] = ASSET_BOTH_UP,
    [ART_LEFT_DOWN] = ASSET_LEFT_DOWN,
    [ART_RIGHT_DOWN] = ASSET_RIGHT_DOWN,
    [ART_BOTH_DOWN] = ASSET_BOTH_DOWN,
    [ART_SLEEPING] = ASSET_SLEEPING,
    [ART_EAR_TWITCH] = ASSET_EAR_TWITCH,
    [ART_FACE_BLINK] = ASSET_FACE_BLINK,
    [ART_FACE_YAWN] = ASSET_FACE_YAWN,
    [ART_FACE_SQUINT] = ASSET_FACE_SQUINT,
    [ART_FACE_SURPRISE] = ASSET_FACE_SURPRISE,
    [ART_EFFECT_HEART] = ASSET_EFFECT_HEART,
    [ART_EFFECT_SPARKLE] = ASSET_EFFECT_SPARKLE,
    [ART_EFFECT_SURPRISE] = ASSET_EFFECT_SURPRISE,
    [ART_EFFECT_SWEAT] = ASSET_EFFECT_SWEAT,
};

static const char *const ART_FILES[NUM_ART] = {
    [ART_BOTH_UP] = "bongo-both-up.svg",
    [ART_LEFT_DOWN] = "bongo-left-down.svg",
    [ART_RIGHT_DOWN] = "bongo-right-down.svg",
    [ART_BOTH_DOWN] = "bongo-both-down.svg",
    [ART_SLEEPING] = "bongo-sleeping.svg",
    [ART_EAR_TWITCH] = "bongo-ear-twitch.svg",
    [ART_FACE_BLINK] = "bongo-face-blink.svg",
    [ART_FACE_YAWN] = "bongo-face-yawn.svg",
    [ART_FACE_SQUINT] = "bongo-face-squint.svg",
    [ART_FACE_SURPRISE] = "bongo-face-surprise.svg",
    [ART_EFFECT_HEART] = "bongo-effect-heart.svg",
    [ART_EFFECT_SPARKLE] = "bongo-effect-sparkle.svg",
    [ART_EFFECT_SURPRISE] = "bongo-effect-surprise.svg",
    [ART_EFFECT_SWEAT] = "bongo-effect-sweat.svg",
};

typedef struct {
  NSVGimage *svg;  // NULL when a skin lacks this optional art
  uint32_t *fill;  // Original shape colors, one per shape
  uint32_t *stroke;
} art_t;

static art_t art[NUM_ART];
static unsigned skin_id;  // Changes whenever art changes
static bool skin_embedded;
static NSVGrasterizer *rasterizer;
static uint32_t random_state = 1;

// =============================================================================
// ARTWORK
// =============================================================================

static void free_art(art_t set[NUM_ART]) {
  for (int i = 0; i < NUM_ART; i++) {
    nsvgDelete(set[i].svg);
    free(set[i].fill);
    free(set[i].stroke);
    set[i] = (art_t){0};
  }
}

// Parses text, which nsvgParse modifies, and records its shape colors.
static bool parse_art(char *text, art_t *out) {
  *out = (art_t){.svg = nsvgParse(text, "px", 96.0F)};
  if (!out->svg) {
    return false;
  }
  size_t count = 0;
  for (NSVGshape *shape = out->svg->shapes; shape; shape = shape->next) {
    count++;
  }
  out->fill = calloc(count ? count : 1, sizeof(*out->fill));
  out->stroke = calloc(count ? count : 1, sizeof(*out->stroke));
  if (!out->fill || !out->stroke) {
    return false;
  }
  size_t i = 0;
  for (NSVGshape *shape = out->svg->shapes; shape; shape = shape->next, i++) {
    out->fill[i] = shape->fill.color;
    out->stroke[i] = shape->stroke.color;
  }
  return true;
}

// Reads one skin file into *out; a missing optional file leaves it empty.
// Returns NULL on success, else why the file was rejected.
static const char *read_skin_file(const char *dir, int index, art_t *out) {
  char path[PATH_MAX];
  int length = snprintf(path, sizeof(path), "%s/%s", dir, ART_FILES[index]);
  if (length < 0 || (size_t)length >= sizeof(path)) {
    return "path too long";
  }
  // Symlinks are followed: home-manager links skin files. O_NONBLOCK keeps
  // a FIFO from blocking the open; fstat rejects it.
  int fd = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
  if (fd < 0) {
    return errno == ENOENT && index >= NUM_POSES ? NULL : strerror(errno);
  }
  const char *reason = NULL;
  char *text = NULL;
  struct stat info;
  if (fstat(fd, &info) < 0) {
    reason = strerror(errno);
  } else if (!S_ISREG(info.st_mode)) {
    reason = "not a regular file";
  } else if (info.st_size > (off_t)SKIN_FILE_MAX) {
    reason = "larger than 1 MiB";
  } else {
    text = malloc((size_t)info.st_size + 1);
    reason = text ? NULL : "out of memory";
  }
  if (text) {
    size_t done = 0;
    while (!reason && done < (size_t)info.st_size) {
      ssize_t got = read(fd, text + done, (size_t)info.st_size - done);
      if (got > 0) {
        done += (size_t)got;
      } else if (got == 0) {
        reason = "file shrank while reading";
      } else if (errno != EINTR) {
        reason = strerror(errno);
      }
    }
    text[done] = '\0';
  }
  close(fd);
  if (!reason && !parse_art(text, out)) {
    reason = "out of memory";
  }
  free(text);
  return reason;
}

// Loads every artwork from dir, or the embedded set when dir is NULL. Each
// must match the size of bongo-both-up.svg; poses are required.
static bool load_art(art_t out[NUM_ART], const char *dir) {
  for (int i = 0; i < NUM_ART; i++) {
    const char *reason = NULL;
    if (dir) {
      reason = read_skin_file(dir, i, &out[i]);
    } else {
      char *copy = strdup(ASSETS[i]);
      reason = copy && parse_art(copy, &out[i]) ? NULL : "out of memory";
      free(copy);
    }
    const NSVGimage *svg = out[i].svg;
    const NSVGimage *base = out[ART_BOTH_UP].svg;
    char message[128];
    // svg is NULL for an absent optional file.
    if (!reason && svg && (svg->width <= 0 || svg->height <= 0)) {
      reason = "not an SVG image";
    } else if (!reason && svg && base &&
               (fabsf(svg->width - base->width) > 0.5F ||
                fabsf(svg->height - base->height) > 0.5F)) {
      snprintf(message, sizeof(message),
               "size %.1fx%.1f differs from bongo-both-up.svg (%.1fx%.1f)",
               (double)svg->width, (double)svg->height, (double)base->width,
               (double)base->height);
      reason = message;
    }
    if (reason) {
      bongocat_log_error("Skin %s/%s: %s", dir ? dir : "(built-in)",
                         ART_FILES[i], reason);
      free_art(out);
      return false;
    }
  }
  return true;
}

void animation_cleanup(void) {
  free_art(art);
  skin_embedded = false;
  skin_id++;
  nsvgDeleteRasterizer(rasterizer);
  rasterizer = NULL;
}

bongocat_error_t animation_init(void) {
  if (!load_art(art, NULL)) {
    animation_cleanup();
    return BONGOCAT_ERROR_MEMORY;
  }
  skin_embedded = true;
  skin_id++;
  rasterizer = nsvgCreateRasterizer();
  if (!rasterizer) {
    animation_cleanup();
    return BONGOCAT_ERROR_MEMORY;
  }
  struct timespec seed;
  clock_gettime(CLOCK_MONOTONIC, &seed);
  random_state = ((uint32_t)seed.tv_sec ^ (uint32_t)seed.tv_nsec) | 1U;
  return BONGOCAT_SUCCESS;
}

bongocat_error_t animation_load_skin(const char *dir) {
  if (!dir && skin_embedded) {
    return BONGOCAT_SUCCESS;
  }
  art_t loaded[NUM_ART] = {0};
  if (!load_art(loaded, dir)) {
    return dir ? BONGOCAT_ERROR_CONFIG : BONGOCAT_ERROR_MEMORY;
  }
  free_art(art);
  memcpy(art, loaded, sizeof(art));
  skin_embedded = !dir;
  skin_id++;
  bongocat_log_info("Skin: %s", dir ? dir : "built-in");
  return BONGOCAT_SUCCESS;
}

float animation_aspect(void) {
  const NSVGimage *svg = art[ART_BOTH_UP].svg;
  return svg ? svg->width / svg->height : 0.0F;
}

// =============================================================================
// FRAME CACHE
// =============================================================================

void frame_cache_free(frame_cache_t *cache) {
  for (int i = 0; i < NUM_ART; i++) {
    free(cache->frames[i].data);
  }
  *cache = (frame_cache_t){0};
}

static bool same_key(const frame_key_t *a, const frame_key_t *b) {
  return a->width == b->width && a->height == b->height &&
         a->mirror_x == b->mirror_x && a->mirror_y == b->mirror_y &&
         a->palette.cat == b->palette.cat &&
         a->palette.outline == b->palette.outline &&
         a->palette.accent == b->palette.accent &&
         a->palette.impact == b->palette.impact;
}

// Bounds of the painted shapes in image units; false when nothing is painted.
static bool painted_bounds(const NSVGimage *svg, float bounds[4]) {
  bool any = false;
  for (const NSVGshape *shape = svg->shapes; shape; shape = shape->next) {
    bool stroked =
        shape->stroke.type != NSVG_PAINT_NONE && shape->strokeWidth > 0;
    if (!(shape->flags & NSVG_FLAGS_VISIBLE) ||
        (shape->fill.type == NSVG_PAINT_NONE && !stroked)) {
      continue;
    }
    // Miter joins and square caps reach past half the stroke width.
    float reach = 1.0F;
    if (shape->strokeLineJoin == NSVG_JOIN_MITER) {
      reach = fmaxf(reach, shape->miterLimit);
    }
    if (shape->strokeLineCap == NSVG_CAP_SQUARE) {
      reach = fmaxf(reach, 1.5F);
    }
    float pad = stroked ? shape->strokeWidth * 0.5F * reach : 0.0F;
    float box[4] = {shape->bounds[0] - pad, shape->bounds[1] - pad,
                    shape->bounds[2] + pad, shape->bounds[3] + pad};
    if (!any) {
      memcpy(bounds, box, sizeof(box));
      any = true;
    } else {
      bounds[0] = fminf(bounds[0], box[0]);
      bounds[1] = fminf(bounds[1], box[1]);
      bounds[2] = fmaxf(bounds[2], box[2]);
      bounds[3] = fmaxf(bounds[3], box[3]);
    }
  }
  return any;
}

static int clamp_float(float value, int limit) {
  if (!(value > 0.0F)) {
    return 0;
  }
  return value < (float)limit ? (int)value : limit;
}

static unsigned int nsvg_color(int rgb) {
  // NSVG_RGB does not parenthesize its arguments.
  unsigned int r = ((unsigned int)rgb >> 16) & 0xFFU;
  unsigned int g = ((unsigned int)rgb >> 8) & 0xFFU;
  unsigned int b = (unsigned int)rgb & 0xFFU;
  return NSVG_RGB(r, g, b);
}

// Maps the artwork's four palette colors to key's, keeping alpha.
static unsigned int recolor(unsigned int original,
                            const cat_palette_t *palette) {
  unsigned int rgb = original & 0xFFFFFFU;
  int target;
  if (rgb == NSVG_RGB(255, 255, 255)) {
    target = palette->cat;
  } else if (rgb == NSVG_RGB(0, 0, 0)) {
    target = palette->outline;
  } else if (rgb == NSVG_RGB(240, 171, 171)) {
    target = palette->accent;
  } else if (rgb == NSVG_RGB(219, 54, 54)) {
    target = palette->impact;
  } else {
    return original;
  }
  return (original & 0xFF000000U) | nsvg_color(target);
}

// Rasterizes one artwork for key: poses fill the cat rectangle, overlays are
// cropped to what they paint. An empty overlay leaves out->data NULL. Returns
// false when out of memory.
static bool rasterize(const art_t *item, bool cropped, const frame_key_t *key,
                      cached_frame_t *out) {
  *out = (cached_frame_t){0};
  NSVGimage *svg = item->svg;
  float scale = (float)key->width / svg->width;
  int x0 = 0;
  int y0 = 0;
  int x1 = key->width;
  int y1 = key->height;
  if (cropped) {
    float bounds[4];
    if (!painted_bounds(svg, bounds)) {
      return true;
    }
    x0 = clamp_float(floorf(bounds[0] * scale) - 1.0F, key->width);
    y0 = clamp_float(floorf(bounds[1] * scale) - 1.0F, key->height);
    x1 = clamp_float(ceilf(bounds[2] * scale) + 1.0F, key->width);
    y1 = clamp_float(ceilf(bounds[3] * scale) + 1.0F, key->height);
    if (x1 <= x0 || y1 <= y0) {
      return true;
    }
  }
  int width = x1 - x0;
  int height = y1 - y0;
  size_t size = (size_t)width * (size_t)height * 4U;
  uint8_t *rgba = calloc(1, size);
  if (!rgba) {
    return false;
  }
  size_t shape_index = 0;
  for (NSVGshape *shape = svg->shapes; shape;
       shape = shape->next, shape_index++) {
    if (shape->fill.type == NSVG_PAINT_COLOR) {
      shape->fill.color = recolor(item->fill[shape_index], &key->palette);
    }
    if (shape->stroke.type == NSVG_PAINT_COLOR) {
      shape->stroke.color = recolor(item->stroke[shape_index], &key->palette);
    }
  }
  nsvgRasterize(rasterizer, svg, (float)-x0, (float)-y0, scale, rgba, width,
                height, width * 4);
  uint32_t *pixels = (uint32_t *)rgba;
  if (key->mirror_x) {
    for (int y = 0; y < height; y++) {
      uint32_t *row = pixels + ((size_t)y * width);
      for (int left = 0, right = width - 1; left < right; left++, right--) {
        uint32_t swap = row[left];
        row[left] = row[right];
        row[right] = swap;
      }
    }
  }
  if (key->mirror_y) {
    for (int top = 0, bottom = height - 1; top < bottom; top++, bottom--) {
      uint32_t *a = pixels + ((size_t)top * width);
      uint32_t *b = pixels + ((size_t)bottom * width);
      for (int x = 0; x < width; x++) {
        uint32_t swap = a[x];
        a[x] = b[x];
        b[x] = swap;
      }
    }
  }
  // RGBA to premultiplied BGRA, the byte order of WL_SHM_FORMAT_ARGB8888.
  for (size_t i = 0; i < size; i += 4) {
    uint8_t r = rgba[i];
    uint8_t g = rgba[i + 1];
    uint8_t b = rgba[i + 2];
    uint8_t a = rgba[i + 3];
    rgba[i] = (uint8_t)((b * a) / 255);
    rgba[i + 1] = (uint8_t)((g * a) / 255);
    rgba[i + 2] = (uint8_t)((r * a) / 255);
  }
  *out = (cached_frame_t){
      .data = rgba,
      .x = key->mirror_x ? key->width - (x0 + width) : x0,
      .y = key->mirror_y ? key->height - (y0 + height) : y0,
      .width = width,
      .height = height,
  };
  return true;
}

bool frame_cache_update(frame_cache_t *cache, const frame_key_t *key,
                        bool *rebuilt) {
  *rebuilt = false;
  if (cache->frames[ART_BOTH_UP].data && cache->skin == skin_id &&
      same_key(&cache->key, key)) {
    return true;
  }
  frame_cache_free(cache);
  *rebuilt = true;
  if (!rasterizer || !art[ART_BOTH_UP].svg || key->width <= 0 ||
      key->height <= 0 ||
      (uint64_t)key->width * (uint64_t)key->height * 4 >
          UINT64_C(256) * 1024 * 1024) {
    return false;
  }
  for (int i = 0; i < NUM_ART; i++) {
    if (art[i].svg &&
        !rasterize(&art[i], i >= ART_OVERLAY, key, &cache->frames[i])) {
      frame_cache_free(cache);
      return false;
    }
  }
  cache->key = *key;
  cache->skin = skin_id;
  bongocat_log_debug("Cached the artwork at %dx%d", key->width, key->height);
  return true;
}

uint32_t argb_premultiplied(int rgb, int alpha) {
  uint32_t a = (uint32_t)alpha;
  uint32_t r = (((uint32_t)rgb >> 16) & 0xFFU) * a / 255U;
  uint32_t g = (((uint32_t)rgb >> 8) & 0xFFU) * a / 255U;
  uint32_t b = ((uint32_t)rgb & 0xFFU) * a / 255U;
  return (a << 24) | (r << 16) | (g << 8) | b;
}

void blit_frame(uint8_t *dest, int dest_width, int dest_height,
                const cached_frame_t *frame, int x, int y) {
  // Clip in 64-bit: offsets come from user configuration.
  int64_t fx = (int64_t)x + frame->x;
  int64_t fy = (int64_t)y + frame->y;
  int64_t x0 = fx < 0 ? -fx : 0;
  int64_t y0 = fy < 0 ? -fy : 0;
  int64_t x1 = (int64_t)dest_width - fx;
  int64_t y1 = (int64_t)dest_height - fy;
  x1 = x1 < frame->width ? x1 : frame->width;
  y1 = y1 < frame->height ? y1 : frame->height;
  for (int64_t row = y0; row < y1; row++) {
    const uint8_t *src = frame->data + ((size_t)row * frame->width * 4);
    uint8_t *out = dest + ((size_t)(row + fy) * dest_width * 4);
    for (int64_t column = x0; column < x1; column++) {
      const uint8_t *s = src + (column * 4);
      uint8_t *d = out + ((column + fx) * 4);
      uint8_t alpha = s[3];
      if (alpha == 255) {
        memcpy(d, s, 4);
      } else if (alpha) {
        // Premultiplied "over".
        for (int channel = 0; channel < 4; channel++) {
          d[channel] =
              (uint8_t)(s[channel] + ((d[channel] * (255 - alpha)) / 255));
        }
      }
    }
  }
}

// =============================================================================
// ANIMATION STATE
// =============================================================================

#define PACE_SLOT_US  INT64_C(100000)  // Width of one frenzy slot
#define EMOTE_BEAT_US INT64_C(100000)  // Cheer alternates paws this often
#define MS_US         INT64_C(1000)

typedef struct {
  const char *name;
  int face;  // ART_NONE keeps the current face
  int effect;
  int duration_ms;
  bool beat;  // Alternate the paws
} emote_spec_t;

static const emote_spec_t EMOTES[NUM_EMOTES] = {
    [EMOTE_HEART] = {.name = "heart",
                     .face = ART_FACE_BLINK,
                     .effect = ART_EFFECT_HEART,
                     .duration_ms = 1500},
    [EMOTE_SPARKLE] = {.name = "sparkle",
                     .face = ART_NONE,
                     .effect = ART_EFFECT_SPARKLE,
                     .duration_ms = 1500},
    [EMOTE_SURPRISE] = {.name = "surprise",
                     .face = ART_FACE_SURPRISE,
                     .effect = ART_EFFECT_SURPRISE,
                     .duration_ms = 1000},
    [EMOTE_CHEER] = {.name = "cheer",
                     .face = ART_FACE_SQUINT,
                     .effect = ART_EFFECT_SPARKLE,
                     .duration_ms = 1200,
                     .beat = true},
};

// Cosmetic choices: xorshift, never the security-sensitive rand().
static uint32_t next_random(void) {
  random_state ^= random_state << 13;
  random_state ^= random_state >> 17;
  random_state ^= random_state << 5;
  return random_state;
}

unsigned anim_random_paw(void) {
  return (next_random() & 1U) ? PAW_LEFT : PAW_RIGHT;
}

int anim_emote_from_name(const char *name) {
  for (int i = 0; i < NUM_EMOTES; i++) {
    if (strcmp(name, EMOTES[i].name) == 0) {
      return i;
    }
  }
  return EMOTE_NONE;
}

const char *anim_emote_name(int emote) {
  return emote >= 0 && emote < NUM_EMOTES ? EMOTES[emote].name : NULL;
}

void anim_emote(anim_state_t *state, int emote, int64_t now) {
  if (emote < 0 || emote >= NUM_EMOTES) {
    return;
  }
  state->emote = emote;
  state->emote_start = now;
  state->emote_until = now + (EMOTES[emote].duration_ms * MS_US);
  state->idle_art = ART_NONE;
}

static int64_t seconds_us(int seconds) {
  return (int64_t)seconds * 1000000;
}

// When the next idle animation plays: the interval after t, jittered by
// +-50% so the cat does not tick like a clock. 0 when disabled.
static int64_t idle_after(const config_t *config, int64_t t) {
  if (!config->idle_animation_interval) {
    return 0;
  }
  int64_t span = seconds_us(config->idle_animation_interval);
  return t + (span / 2) + (int64_t)(next_random() % (uint64_t)span);
}

void anim_reset(anim_state_t *state, const config_t *config, int64_t now) {
  *state = (anim_state_t){
      .last_input = now,
      .next_idle = idle_after(config, now),
      .idle_art = ART_NONE,
      .emote = EMOTE_NONE,
      .pace_slot = now / PACE_SLOT_US,
      .pose = config->idle_frame,
      .face = ART_NONE,
      .effect = ART_NONE,
  };
}

static void press(anim_state_t *state, unsigned paws, int64_t until) {
  if (paws & PAW_LEFT) {
    state->left_until = until;
  }
  if (paws & PAW_RIGHT) {
    state->right_until = until;
  }
}

static void earliest(int64_t *deadline, int64_t candidate, int64_t now) {
  if (candidate > now && (!*deadline || candidate < *deadline)) {
    *deadline = candidate;
  }
}

// Moves the press ring to now, emptying the slots that passed.
static void pace_advance(anim_state_t *state, int64_t now) {
  int64_t slot = now / PACE_SLOT_US;
  int64_t gap = slot - state->pace_slot;
  if (gap < 0 || gap >= PACE_SLOTS) {
    memset(state->pace, 0, sizeof(state->pace));
  } else {
    for (int64_t passed = state->pace_slot + 1; passed <= slot; passed++) {
      state->pace[passed % PACE_SLOTS] = 0;
    }
  }
  state->pace_slot = slot;
}

// When the presses of the last second drop below threshold, as the oldest
// slots expire one by one.
static int64_t frenzy_end(const anim_state_t *state, uint32_t sum,
                          uint32_t threshold) {
  int64_t oldest = state->pace_slot - (PACE_SLOTS - 1);
  for (int k = 0; k < PACE_SLOTS; k++) {
    sum -= state->pace[(state->pace_slot + 1 + k) % PACE_SLOTS];
    if (sum < threshold) {
      return (oldest + k + PACE_SLOTS) * PACE_SLOT_US;
    }
  }
  return 0;
}

// Picks a blink, an ear twitch or a yawn. Twitches need the both-up pose,
// the one the ear-twitch artwork is drawn from.
static void start_idle(anim_state_t *state, const config_t *config,
                       int64_t now) {
  uint32_t roll = next_random() % 6;
  int clip = ART_FACE_BLINK;
  int64_t duration = 150 * MS_US;
  if (roll >= 5) {
    clip = ART_FACE_YAWN;
    duration = 1500 * MS_US;
  } else if (roll >= 3 && config->idle_frame == ART_BOTH_UP) {
    clip = ART_EAR_TWITCH;
    duration = 300 * MS_US;
  }
  state->idle_art = clip;
  state->idle_until = now + duration;
  state->next_idle = idle_after(config, now);
}

static const emote_spec_t *current_emote(const anim_state_t *state) {
  return state->emote == EMOTE_NONE ? NULL : &EMOTES[state->emote];
}

static uint32_t pace_sum(const anim_state_t *state) {
  uint32_t sum = 0;
  for (int i = 0; i < PACE_SLOTS; i++) {
    sum += state->pace[i];
  }
  return sum;
}

// Applies presses and holds. Input during scheduled sleep is discarded, not
// replayed afterwards.
static void take_input(anim_state_t *state, const config_t *config,
                       unsigned paws, const anim_step_t *step) {
  int64_t now = step->now;
  if (step->sleeping) {
    state->held = 0;
    return;
  }
  if (paws) {
    int64_t pressed = step->input_time > 0 && step->input_time <= now
                          ? step->input_time
                          : now;
    press(state, paws, pressed + (config->keypress_duration * MS_US));
    state->last_input = pressed;
    state->idle_art = ART_NONE;
    state->next_idle = idle_after(config, pressed);
  }
  uint16_t *slot = &state->pace[state->pace_slot % PACE_SLOTS];
  *slot = step->presses > (unsigned)(UINT16_MAX - *slot)
              ? UINT16_MAX
              : (uint16_t)(*slot + step->presses);
  // A held key keeps the cat awake, and its release counts as input: no
  // step runs during a long hold.
  if (step->held != state->held) {
    state->last_input = now;
    state->next_idle = idle_after(config, now);
  } else if (step->held) {
    state->last_input = now;
  }
  state->held = step->held;
}

// Picks the face and effect over the pose: an idle animation while idle,
// then an emote or a frenzy on top.
static void dress(anim_state_t *state, const config_t *config, bool idle,
                  int64_t now) {
  state->face = state->effect = ART_NONE;
  if (!idle) {
    state->idle_art = ART_NONE;
  } else {
    if (now >= state->idle_until) {
      state->idle_art = ART_NONE;
    }
    if (state->idle_art == ART_NONE && config->idle_frame != ART_SLEEPING &&
        state->next_idle && now >= state->next_idle) {
      start_idle(state, config, now);
    }
    if (state->idle_art == ART_EAR_TWITCH) {
      state->pose = ART_EAR_TWITCH;
    } else {
      state->face = state->idle_art;
    }
  }
  const emote_spec_t *emote = current_emote(state);
  if (emote) {
    state->face = emote->face == ART_NONE ? state->face : emote->face;
    state->effect = emote->effect;
  } else if (state->frenzy) {
    state->face = ART_FACE_SQUINT;
    state->effect = ART_EFFECT_SWEAT;
  }
  if (state->pose == ART_SLEEPING) {
    state->face = ART_NONE;  // Faces are drawn for open eyes
  }
}

// The next time the awake cat can change.
static int64_t next_deadline(const anim_state_t *state, const config_t *config,
                             bool idle, int64_t sleep_at, int64_t now) {
  int64_t deadline = 0;
  earliest(&deadline, state->left_until, now);
  earliest(&deadline, state->right_until, now);
  if (state->idle_art != ART_NONE) {
    earliest(&deadline, state->idle_until, now);
  } else if (idle && config->idle_frame != ART_SLEEPING) {
    earliest(&deadline, state->next_idle, now);
  }
  const emote_spec_t *emote = current_emote(state);
  if (emote) {
    earliest(&deadline, state->emote_until, now);
    if (emote->beat) {
      int64_t beat = (now - state->emote_start) / EMOTE_BEAT_US;
      earliest(&deadline, state->emote_start + ((beat + 1) * EMOTE_BEAT_US),
               now);
    }
  }
  earliest(&deadline, sleep_at, now);
  if (state->frenzy) {
    earliest(
        &deadline,
        frenzy_end(state, pace_sum(state), (uint32_t)config->frenzy_threshold),
        now);
  }
  return deadline;
}

int64_t anim_step(anim_state_t *state, const config_t *config, unsigned paws,
                  const anim_step_t *step) {
  int64_t now = step->now;
  if (step->paused) {
    state->left_until = state->right_until = 0;
    state->idle_art = ART_NONE;
    state->emote = EMOTE_NONE;
    memset(state->pace, 0, sizeof(state->pace));
    state->pose = config->idle_frame;
    state->face = state->effect = ART_NONE;
    state->frenzy = state->asleep = false;
    return 0;
  }
  pace_advance(state, now);
  if (!config->idle_animation_interval) {
    state->next_idle = 0;
  } else if (!state->next_idle) {
    state->next_idle = idle_after(config, now);
  }
  take_input(state, config, paws, step);
  uint32_t threshold = (uint32_t)config->frenzy_threshold;
  state->frenzy = threshold && pace_sum(state) >= threshold;
  if (step->sleeping || now >= state->emote_until) {
    state->emote = EMOTE_NONE;
  }
  // An emote wakes the cat from idle sleep while it plays.
  int64_t sleep_at =
      config->idle_sleep_timeout
          ? state->last_input + seconds_us(config->idle_sleep_timeout)
          : 0;
  state->asleep = (step->sleeping || (sleep_at && now >= sleep_at)) &&
                  state->emote == EMOTE_NONE;
  if (state->asleep) {
    state->pose = ART_SLEEPING;
    state->face = state->effect = state->idle_art = ART_NONE;
    state->frenzy = false;
    return 0;  // Input or the schedule wakes the cat.
  }
  // A paw stays down while held, and at least keypress_duration per press.
  unsigned held = step->sleeping ? 0 : step->held;
  bool left = now < state->left_until || (held & PAW_LEFT);
  bool right = now < state->right_until || (held & PAW_RIGHT);
  const emote_spec_t *emote = current_emote(state);
  if (emote && emote->beat) {
    int64_t beat = (now - state->emote_start) / EMOTE_BEAT_US;
    left |= beat % 2 == 0;
    right |= beat % 2 == 1;
  }
  state->pose = frame_from_paw_state(left, right, config->idle_frame);
  bool idle = !left && !right && !emote && !state->frenzy;
  dress(state, config, idle, now);
  return next_deadline(state, config, idle, sleep_at, now);
}

bool sleep_schedule(const config_t *config, time_t now, time_t *next_change) {
  *next_change = 0;
  if (!config->enable_scheduled_sleep) {
    return false;
  }
  struct tm local;
  localtime_r(&now, &local);
  int minute = (local.tm_hour * 60) + local.tm_min;
  int begin = config->sleep_begin;
  int end = config->sleep_end;
  bool sleeping = begin < end ? minute >= begin && minute < end
                              : minute >= begin || minute < end;
  int target = sleeping ? end : begin;
  struct tm change = local;
  change.tm_hour = target / 60;
  change.tm_min = target % 60;
  change.tm_sec = 0;
  change.tm_isdst = -1;
  if (target <= minute) {
    change.tm_mday++;
  }
  *next_change = mktime(&change);
  if (*next_change <= now) {
    *next_change = now + 60;  // Unrepresentable or skipped local time
  }
  return sleeping;
}
