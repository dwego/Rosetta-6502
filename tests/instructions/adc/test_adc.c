#include "adc_helpers.h"

/*
   ADC Instruction Tests

   These tests verify binary addition, input carry, unsigned carry, signed
   overflow, zero, and negative processor flags.
*/

static const ADCCase adc_cases[] = {
  {
    .label = "simple addition",
    .accumulator = 0x01,
    .operand = 0x01,
    .carry_in = false,
    .expected_result = 0x02,
    .expected_carry = false,
    .expected_zero = false,
    .expected_overflow = false,
    .expected_negative = false,
  },
  {
    .label = "unsigned carry",
    .accumulator = 0xFF,
    .operand = 0x01,
    .carry_in = false,
    .expected_result = 0x00,
    .expected_carry = true,
    .expected_zero = true,
    .expected_overflow = false,
    .expected_negative = false,
  },
  {
    .label = "input carry",
    .accumulator = 0x00,
    .operand = 0xFF,
    .carry_in = true,
    .expected_result = 0x00,
    .expected_carry = true,
    .expected_zero = true,
    .expected_overflow = false,
    .expected_negative = false,
  },
  {
    .label = "positive signed overflow",
    .accumulator = 0x7F,
    .operand = 0x01,
    .carry_in = false,
    .expected_result = 0x80,
    .expected_carry = false,
    .expected_zero = false,
    .expected_overflow = true,
    .expected_negative = true,
  },
  {
    .label = "negative signed overflow",
    .accumulator = 0x80,
    .operand = 0x80,
    .carry_in = false,
    .expected_result = 0x00,
    .expected_carry = true,
    .expected_zero = true,
    .expected_overflow = true,
    .expected_negative = false,
  },
};

/*
   test_adc_binary_cases - Execute all binary-mode ADC test vectors.
*/
static void
test_adc_binary_cases (void)
{
  size_t case_count
      = sizeof adc_cases / sizeof adc_cases[0];

  for (size_t index = 0; index < case_count; ++index)
    {
      test_adc_case (&adc_cases[index]);

      /*
         Restore the shared CPU and memory state before the following case.
      */
      resetCPU (&cpu, &mem);
    }
}

/*
   test_all_adc - Register all ADC instruction tests with Unity.
*/
void
test_all_adc (void)
{
  RUN_TEST (test_adc_binary_cases);
}