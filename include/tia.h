#ifndef TIA_H
#define TIA_H

#include "config.h"

/* Atari 2600 Television Interface Adaptor (NTSC): video and sound. */

#define TIA_WIDTH 160
#define TIA_LINE_CLOCKS 228 /* 68 blank + 160 visible */
#define TIA_HBLANK 68
#define TIA_MAX_LINES 320
#define TIA_FIRST_LINE 34 /* first line shown */
#define TIA_VISIBLE_LINES 210
#define TIA_SAMPLE_RATE 31440 /* two samples per scanline */

void tia_reset (void);
/* Draw the beam up to an absolute colour clock. */
void tia_run_to (QWord clock);
void tia_write (Byte reg, Byte data);
Byte tia_read (Byte reg);
void tia_set_fire (bool pressed);
/* True once per finished frame. */
bool tia_take_frame (void);
/* True once after a write to WSYNC. */
bool tia_take_wsync (void);
void tia_render (uint32_t *pixels);
size_t tia_audio (int16_t *samples, size_t max);

#endif /* TIA_H */
