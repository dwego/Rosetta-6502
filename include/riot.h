#ifndef RIOT_H
#define RIOT_H

#include "config.h"

/* MOS 6532 RIOT: 128 bytes of RAM, two I/O ports and a timer. */

void riot_reset (void);
/* Fill the RAM with garbage, as at power-on. */
void riot_randomize (uint32_t *state);
Byte riot_ram_read (Byte address);
void riot_ram_write (Byte address, Byte data);
/* cycle: CPU cycle of the access. */
Byte riot_io_read (Word address, QWord cycle);
void riot_io_write (Word address, Byte data, QWord cycle);
/* Levels on the input pins: joysticks (port A) and switches (port B). */
void riot_set_inputs (Byte port_a, Byte port_b);

typedef struct
{
  Byte timer;
  unsigned interval;
  bool underflow;
  Byte port_a, port_b, ddr_a, ddr_b;
} RiotState;

/* The state at a CPU cycle. Unlike a read, changes nothing. */
void riot_inspect (QWord cycle, RiotState *state);

#endif /* RIOT_H */
