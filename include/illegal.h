#ifndef ILLEGAL_H
#define ILLEGAL_H

#include "bus.h"
#include "cpu6502.h"
#include "mem6502.h"

/* Run an undocumented NMOS opcode already fetched. False for the JAM ones. */
bool run_illegal_instruction (Bus6502 *bus, MEM6502 *memory, CPU6502 *cpu,
                              Byte opcode);

#endif /* ILLEGAL_H */
