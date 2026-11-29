/* Cat artwork, embedded verbatim and NUL-terminated so it can be parsed as a
   C string. Paths are relative to the repository root, where builds run. */

  .section .rodata

  .globl ASSET_BOTH_UP, ASSET_LEFT_DOWN, ASSET_RIGHT_DOWN, ASSET_BOTH_DOWN
  .globl ASSET_SLEEPING, ASSET_EAR_TWITCH
  .globl ASSET_FACE_BLINK, ASSET_FACE_YAWN, ASSET_FACE_SQUINT
  .globl ASSET_FACE_SURPRISE
  .globl ASSET_EFFECT_HEART, ASSET_EFFECT_SPARKLE, ASSET_EFFECT_SURPRISE
  .globl ASSET_EFFECT_SWEAT

ASSET_BOTH_UP:
  .incbin "assets/svg/bongo-both-up.svg"
  .byte 0
ASSET_LEFT_DOWN:
  .incbin "assets/svg/bongo-left-down.svg"
  .byte 0
ASSET_RIGHT_DOWN:
  .incbin "assets/svg/bongo-right-down.svg"
  .byte 0
ASSET_BOTH_DOWN:
  .incbin "assets/svg/bongo-both-down.svg"
  .byte 0
ASSET_SLEEPING:
  .incbin "assets/svg/bongo-sleeping.svg"
  .byte 0
ASSET_EAR_TWITCH:
  .incbin "assets/svg/bongo-ear-twitch.svg"
  .byte 0
ASSET_FACE_BLINK:
  .incbin "assets/svg/bongo-face-blink.svg"
  .byte 0
ASSET_FACE_YAWN:
  .incbin "assets/svg/bongo-face-yawn.svg"
  .byte 0
ASSET_FACE_SQUINT:
  .incbin "assets/svg/bongo-face-squint.svg"
  .byte 0
ASSET_FACE_SURPRISE:
  .incbin "assets/svg/bongo-face-surprise.svg"
  .byte 0
ASSET_EFFECT_HEART:
  .incbin "assets/svg/bongo-effect-heart.svg"
  .byte 0
ASSET_EFFECT_SPARKLE:
  .incbin "assets/svg/bongo-effect-sparkle.svg"
  .byte 0
ASSET_EFFECT_SURPRISE:
  .incbin "assets/svg/bongo-effect-surprise.svg"
  .byte 0
ASSET_EFFECT_SWEAT:
  .incbin "assets/svg/bongo-effect-sweat.svg"
  .byte 0

  .section .note.GNU-stack, "", %progbits
