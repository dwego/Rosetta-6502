#ifndef MEM6502_H
#define MEM6502_H


#include "bus.h"
#include "memory_map.h"
#include "config.h"
#include "access_type.h"
typedef struct CPU6502 CPU6502;

#define RAM_SIZE 65536

#define ROM_SIZE 4096

/*
   MEM6502 - 6502 Emulated Memory

   This is a header file for the mem6502.c

   This module provides an emulation of the memory system for the MOS
   Technology 6502 processor.

   The MOS 6502 processor, utilized in various computers and game consoles of
   the 1970s and 1980s, interacts with an addressable memory space. This module
   emulates a simplified version of this memory system, allowing the 6502
   instructions to read from and write to memory.

   The emulated memory is represented by a structure called MEM6502, containing
   an array of bytes to mimic RAM. The maximum size of this memory is defined
   as MAX_MEM (65 Kilobytes).
*/

// Maximum memory size for the 6502 system.
extern const DWord MAX_MEM;

// Structure representing the memory for the 6502 system.
typedef struct MEM6502
{
  Byte *Data; // Emulates RAM to allocate 65 Kilobytes for storing data.

  /* A machine with its own memory map sets these. NULL uses the default. */
  Byte (*read) (void *context, Word address);
  void (*write) (void *context, Word address, Byte data);
  void *context;
} MEM6502;

// Initializes memory to 65 Kilobytes (64 * 1024 Bytes).
void initializeMem6502 (MEM6502 *memory);

// Frees 65 Kilobytes of RAM.
void freeMem6502 (MEM6502 *memory);

void cpu_read (Bus6502 *bus, const MEM6502 *memory, Word address);
void cpu_write (Bus6502 *bus, MEM6502 *memory, Word address, Byte data);

/* Read through the bus and return the value. */
static inline Byte
cpu_read_byte (Bus6502 *bus, const MEM6502 *memory, Word address)
{
  cpu_read (bus, memory, address);
  return bus->data;
}

#endif // MEM6502_H
