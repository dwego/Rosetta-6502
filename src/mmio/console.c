#include "console.h"

Console console = { .random_state = 0x6502 };

Byte
console_read (Word address)
{
  switch (address)
    {
    case REG_PAD:
      return console.pad;
    case REG_RANDOM:
      /* xorshift32: repeatable from power-on. */
      console.random_state ^= console.random_state << 13;
      console.random_state ^= console.random_state >> 17;
      console.random_state ^= console.random_state << 5;
      return (Byte)(console.random_state >> 8);
    case REG_FRAME:
      return console.frame;
    case REG_CTRL:
      return console.ctrl;
    case REG_SOUND_LO:
      return console.sound_lo;
    case REG_SOUND_HI:
      return console.sound_hi;
    case REG_SOUND_CTRL:
      return console.sound_ctrl;
    default:
      return 0;
    }
}

void
console_write (Word address, Byte data)
{
  switch (address)
    {
    case REG_CTRL:
      console.ctrl = data;
      break;
    case REG_SOUND_LO:
      console.sound_lo = data;
      break;
    case REG_SOUND_HI:
      console.sound_hi = data;
      break;
    case REG_SOUND_CTRL:
      console.sound_ctrl = data;
      break;
    default:
      break;
    }
}

unsigned
console_tone (void)
{
  if (!(console.sound_ctrl & 1))
    return 0;

  return (unsigned)console.sound_hi << 8 | console.sound_lo;
}
