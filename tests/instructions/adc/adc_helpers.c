#include "adc_helpers.h"

#include <stdio.h>

/*
   ADC Test Helpers

   This module provides reusable validation for binary-mode ADC test cases.
*/

/*
   test_adc_case - Run an ADC immediate instruction and validate its result.
*/
void
test_adc_case (const ADCCase *test_case)
{
  cpu.A = test_case->accumulator;
  cpu.Flag.C = test_case->carry_in;

  const Byte program[] = {
    INS_ADC_IM,
    test_case->operand,
  };

  load_and_run (program, sizeof program, 2);

  char message[64];

  snprintf (message,
            sizeof message,
            "ADC result: %s",
            test_case->label);

  TEST_ASSERT_EQUAL_HEX8_MESSAGE (
      test_case->expected_result,
      cpu.A,
      message);

  TEST_ASSERT_EQUAL_MESSAGE (
      test_case->expected_carry,
      cpu.Flag.C,
      "ADC carry flag");

  TEST_ASSERT_EQUAL_MESSAGE (
      test_case->expected_zero,
      cpu.Flag.Z,
      "ADC zero flag");

  TEST_ASSERT_EQUAL_MESSAGE (
      test_case->expected_overflow,
      cpu.Flag.V,
      "ADC overflow flag");

  TEST_ASSERT_EQUAL_MESSAGE (
      test_case->expected_negative,
      cpu.Flag.N,
      "ADC negative flag");
}