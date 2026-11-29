#ifndef BONGOCAT_H
#define BONGOCAT_H

#define BONGOCAT_VERSION "2.1.1"

#define MAX_OUTPUTS 8  // Monitors tracked at once

// Artwork: one SVG each, embedded from assets/svg/ or read from skin_dir.
// Poses fill the cat rectangle; faces and effects are drawn over a pose.
enum {
  ART_BOTH_UP,
  ART_LEFT_DOWN,
  ART_RIGHT_DOWN,
  ART_BOTH_DOWN,
  ART_SLEEPING,
  ART_EAR_TWITCH,
  ART_FACE_BLINK,
  ART_FACE_YAWN,
  ART_FACE_SQUINT,
  ART_FACE_SURPRISE,
  ART_EFFECT_HEART,
  ART_EFFECT_SPARKLE,
  ART_EFFECT_SURPRISE,
  ART_EFFECT_SWEAT,
  NUM_ART,
};
#define NUM_POSES   5               // idle_frame choices; required in skins
#define ART_OVERLAY ART_FACE_BLINK  // First art rasterized cropped
#define ART_NONE    (-1)

// Device kinds whose keys and buttons play the paws.
#define SOURCE_KEYBOARD 1U
#define SOURCE_MOUSE    2U
#define SOURCE_GAMEPAD  4U

#endif  // BONGOCAT_H
