#ifndef CART_H
#define CART_H

#include "config.h"

/*
   Cartridges. mapper is NULL for automatic by size, or one of:
   2k 4k f8 f6 f4 f8sc f6sc f4sc fa e0 3f
*/
bool cart_insert (const Byte *image, size_t size, const char *mapper);
/* address: 13-bit, with bit 12 set. */
Byte cart_read (Word address);
/* False when nothing in the cartridge reacts to the write. */
bool cart_write (Word address, Byte data);
/* Writes below $1000 that a 3F cartridge watches. */
void cart_snoop_write (Word address, Byte data);
/* Read without switching banks. */
Byte cart_peek (Word address);
int cart_bank (void);
/* How the image is divided. Read only: asking never switches banks. */
typedef struct
{
  const char *mapper; /* "4k", "f4sc"... */
  unsigned bank_size, banks;
  unsigned ram_size; /* cartridge RAM, mapped at the start of each bank */
  /* Addresses that switch banks, as offsets in the 4 KiB window.
     hotspot_count is 0 when there are none. */
  unsigned hotspot_first, hotspot_count;
  bool hotspots_every_bank; /* false: only in the last bank */
} CartLayout;

void cart_layout (CartLayout *layout);
/* Whether the bank is visible to the CPU right now. */
bool cart_bank_mapped (unsigned bank);
/* The whole cartridge image. */
const Byte *cart_image (size_t *size);

#endif /* CART_H */
