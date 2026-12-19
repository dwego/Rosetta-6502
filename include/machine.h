#ifndef MACHINE_H
#define MACHINE_H

#include "config.h"

/* What a front end needs to run an emulated machine. */
typedef struct
{
  const char *title;
  int width, height;                 /* framebuffer, in pixels */
  int display_width, display_height; /* aspect ratio on screen */
  int sample_rate;                   /* audio, signed 16-bit mono */

  /* Emulate one video frame. False when the CPU halts. */
  bool (*run_frame) (void);
  /* Write width x height ARGB pixels. */
  void (*render) (uint32_t *pixels);
  /* PAD_* bits from console.h. */
  void (*set_buttons) (Byte buttons);
  /* Fetch the samples produced by the last frame. */
  size_t (*audio) (int16_t *samples, size_t max);
} Machine;

extern const Machine rosetta_machine;
extern const Machine atari2600_machine;

#define MAX_FRAME_WIDTH 256
#define MAX_FRAME_HEIGHT 240
#define MAX_FRAME_SAMPLES 2048

#endif /* MACHINE_H */
