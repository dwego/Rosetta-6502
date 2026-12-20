#ifndef OPCODES_H
#define OPCODES_H

#include "config.h"

typedef enum
{
  AM_IMP, AM_ACC, AM_IMM, AM_ZP, AM_ZPX, AM_ZPY, AM_ABS, AM_ABSX, AM_ABSY,
  AM_IND, AM_INDX, AM_INDY, AM_REL
} AddressMode;

typedef struct
{
  const char *name; /* lower case: not part of the documented set */
  Byte mode;
  Byte cycles; /* without page-cross and branch penalties */
} Opcode;

extern const Opcode opcode_table[256];

int opcode_length (Byte opcode);
/* Write "LDA $80,X" style text. bytes holds the whole instruction. */
void disassemble (Word address, const Byte bytes[3], char *out, size_t size);

#endif /* OPCODES_H */
