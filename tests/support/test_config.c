#include "test_config.h"

#include <string.h>

/*
   Shared emulator state used by the instruction tests.
*/
CPU6502 cpu;
Bus6502 bus;
MEM6502 mem;

#define TEST_PROGRAM_START 0x0200

void
load_and_run (const Byte *program,
              size_t length,
              Word expected_cycles)
{
  TEST_ASSERT_NOT_NULL (program);
  TEST_ASSERT_GREATER_THAN_UINT32 (0, length);

  memcpy (&mem.Data[TEST_PROGRAM_START],
          program,
          length);

  cpu.PC = TEST_PROGRAM_START;
  total_cycles_executed = 0;

  TEST_ASSERT_TRUE (
      run_cpu_instruction (&bus, &mem, &cpu));

  TEST_ASSERT_EQUAL_UINT64 (
      expected_cycles,
      total_cycles_executed);
}