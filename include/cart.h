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
/* The whole cartridge image. */
const Byte *cart_image (size_t *size);

#endif /* CART_H */
