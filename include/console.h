#ifndef CONSOLE_H
#define CONSOLE_H

#include "config.h"

/* Registers at $D002-$D008. See docs/hardware.md. */
#define REG_PAD 0xD002
#define REG_RANDOM 0xD003
#define REG_FRAME 0xD004
#define REG_CTRL 0xD005
#define REG_SOUND_LO 0xD006
#define REG_SOUND_HI 0xD007
#define REG_SOUND_CTRL 0xD008

#define CTRL_VBLANK_NMI 0x01
#define CTRL_TILE_MODE 0x02

#define PAD_UP 0x01
#define PAD_DOWN 0x02
#define PAD_LEFT 0x04
#define PAD_RIGHT 0x08
#define PAD_A 0x10
#define PAD_B 0x20
#define PAD_START 0x40
#define PAD_SELECT 0x80

typedef struct
{
  Byte pad;
  Byte frame;
  Byte ctrl;
  Byte sound_lo;
  Byte sound_hi;
  Byte sound_ctrl;
  uint32_t random_state;
} Console;

extern Console console;

Byte console_read (Word address);
void console_write (Word address, Byte data);
/* Tone frequency in Hz, or 0 when silent. */
unsigned console_tone (void);

#endif /* CONSOLE_H */
