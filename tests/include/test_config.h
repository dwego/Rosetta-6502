#ifndef TEST_CONFIG_H
#define TEST_CONFIG_H

#include "unity.h"

#include "bus.h"
#include "cpu6502.h"
#include "cpu_exec.h"
#include "mem6502.h"

extern CPU6502 cpu;
extern Bus6502 bus;
extern MEM6502 mem;

/*
   load_and_run - Load and execute a small program used by instruction tests.
*/
void load_and_run (const Byte *program,
                   size_t length,
                   Word expected_cycles);

#endif /* TEST_CONFIG_H */