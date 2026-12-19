#ifndef ATARI2600_H
#define ATARI2600_H

#include "config.h"

/* Load a 2, 4, 8 (F8), 16 (F6) or 32 KiB (F4) cartridge and power on. */
bool atari2600_load (const char *filename);
bool atari2600_insert (const Byte *image, size_t size);

/* Access as the CPU sees it, for tests. */
Byte atari2600_peek (Word address);

#endif /* ATARI2600_H */
