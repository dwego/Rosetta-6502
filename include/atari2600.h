#ifndef ATARI2600_H
#define ATARI2600_H

#include "config.h"

typedef struct
{
  const char *mapper;  /* NULL: by size */
  bool random_memory;  /* garbage in RAM and registers at power-on */
  uint32_t seed;
  bool pal;
  bool full_frame;     /* show every scanline */
  bool paddle;
  bool phosphor;       /* blend flickering frames */
  bool warnings;       /* report things that break on a real console */
  bool watch;          /* reload when the file changes */
  long trace;          /* print this many instructions */
  int break_address;   /* -1: none */
} Atari2600Options;

/* Applies to the next load or insert. */
void atari2600_configure (const Atari2600Options *options);

/* Load a cartridge file and power on. */
bool atari2600_load (const char *filename);
bool atari2600_insert (const Byte *image, size_t size);

/* Access as the CPU sees it, for tests. */
Byte atari2600_peek (Word address);
/* Warnings printed since power-on. */
int atari2600_warning_count (void);

#endif /* ATARI2600_H */
