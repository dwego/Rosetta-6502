#ifndef MACHINE_H
#define MACHINE_H

#include "config.h"

typedef struct
{
  Byte pad[2];        /* PAD_* bits from console.h */
  bool hard[2];       /* 2600 difficulty switches */
  bool black_white;   /* 2600 TV type switch */
  Byte paddle;        /* 0-255, from the mouse */
  bool paddle_button;
} Input;

/* What a front end needs to run an emulated machine. */
typedef struct
{
  const char *title;
  int width, height;                 /* framebuffer, in pixels */
  int display_width, display_height; /* aspect ratio on screen */
  int sample_rate;                   /* audio, signed 16-bit mono */

  /* Emulate one video frame. False when the CPU halts. */
  bool (*run_frame) (void);
  /* Duration of the last frame in seconds. NULL means 1/60. */
  double (*frame_seconds) (void);
  /* Write width x height ARGB pixels. */
  void (*render) (uint32_t *pixels);
  void (*set_input) (const Input *input);
  /* Fetch the samples produced by the last frame. */
  size_t (*audio) (int16_t *samples, size_t max);
  /* Debugger keys. NULL when the machine has none. */
  void (*command) (char key);
} Machine;

extern const Machine rosetta_machine;
extern Machine atari2600_machine;

#define MAX_FRAME_WIDTH 256
#define MAX_FRAME_HEIGHT 320
#define MAX_FRAME_SAMPLES 2048

#endif /* MACHINE_H */
