#include "unity.h"

#include "instructions/adc/test_adc.h"
#include "instructions/cpu/test_regressions.h"
#include "instructions/atari/test_atari2600.h"
#include "instructions/monitor/test_monitor.h"
#include "test_template.h"

/*
   Rosetta-6502 Test Runner

   This executable registers and runs all enabled test groups.
*/
int
main (void)
{
  UNITY_BEGIN ();

  test_all_adc ();
  test_all_regressions ();
  test_all_cycles ();
  test_all_atari2600 ();
  test_all_monitor ();

  return UNITY_END ();
}