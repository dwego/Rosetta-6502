#include "test_template.h"
#include "test_config.h"

#include <string.h>

/*
   Test Fixture Lifecycle

   Unity calls setUp before each test and tearDown after each test.
*/

void
setUp (void)
{
  memset (&cpu, 0, sizeof cpu);
  memset (&bus, 0, sizeof bus);

  initializeMem6502 (&mem);

  cpu.SP = 0xFD;
  cpu.Flag.I = 1;
  cpu.Flag.Unused = 1;

  total_cycles_executed = 0;
  clock_init ();
}

void
tearDown (void)
{
  freeMem6502 (&mem);
}