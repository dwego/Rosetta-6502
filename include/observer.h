#ifndef OBSERVER_H
#define OBSERVER_H

#include "config.h"

/*
   Passive hooks into a running machine, for inspection tools.

   A machine calls them after it has done the work, so an observer cannot
   change emulation. With no observer installed the cost is one pointer test.
*/

typedef enum
{
  ACCESS_TO_ROM,
  ACCESS_TO_RAM,      /* index: offset into RAM */
  ACCESS_TO_REGISTER, /* video registers. index: register number */
  ACCESS_TO_IO        /* index: low address bits */
} AccessTarget;

typedef struct
{
  void *context;

  /* Every bus access of the CPU, opcode fetches included. */
  void (*access) (void *context, AccessTarget target, unsigned index,
                  Byte data, bool write);
  /* After each instruction. line: scanline it started on. halted: cycles
     the CPU was then held waiting for the video chip. */
  void (*instruction) (void *context, Byte opcode, int line, unsigned cycles,
                       unsigned halted);
  void (*frame) (void *context);
  /* A new image was loaded and the machine powered on. */
  void (*reset) (void *context);
  /* Something that would misbehave on real hardware. */
  void (*warning) (void *context, const char *text);
} Observer;

#endif /* OBSERVER_H */
