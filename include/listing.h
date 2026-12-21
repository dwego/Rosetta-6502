#ifndef LISTING_H
#define LISTING_H

#include "config.h"

/*
   Reader for DASM listing files (dasm -l). The listing says which bytes of a
   ROM were emitted, and by which source line. DASM prints the origin, not the
   relocated address, so logical addresses are rebuilt from the rorg operands.
*/

typedef enum
{
  LINE_OTHER,
  LINE_CODE,   /* a 6502 instruction */
  LINE_DATA,   /* .byte, .word, hex, incbin... */
  LINE_FILL,   /* ds, dv and align padding */
  LINE_EQUATE, /* name = value */
  LINE_ORG,
  LINE_RORG,
  LINE_REND,
  LINE_SEGMENT,
  LINE_ALIGN
} LineKind;

typedef struct
{
  char file[64];
  int number;
  LineKind kind;
  bool uninitialised; /* in a seg.u segment: reserves RAM, emits nothing */
  DWord address;      /* as printed: where the byte goes in the image */
  DWord physical;     /* the same, after align has been resolved */
  DWord logical;      /* the address the program sees: rorg applied */
  bool reserved;      /* in a segment whose name says "reserved" */
  Byte bytes[4];      /* the listing prints at most four */
  int shown;
  bool truncated;     /* more bytes than the listing shows */
  DWord length;       /* bytes emitted or reserved */
  bool length_known;  /* false: length is only a lower bound */
  char label[32];
  char op[12];
  char operand[96];
} ListingLine;

typedef struct
{
  ListingLine *lines;
  size_t count, capacity;
  bool partial; /* "list off": some lines were not listed */
} Listing;

/* The listing must be empty (zeroed) or freed. */
bool listing_load (Listing *listing, const char *path);
/* directory: where incbin files are looked for. NULL: current directory. */
bool listing_parse (Listing *listing, const char *text, const char *directory);
void listing_free (Listing *listing);

#endif /* LISTING_H */
