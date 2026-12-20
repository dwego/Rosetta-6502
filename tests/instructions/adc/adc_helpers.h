#ifndef ADC_HELPERS_H
#define ADC_HELPERS_H

#include "test_config.h"

/*
   ADC Test Case

   Represents one binary-mode ADC operation and the processor state expected
   after its execution.
*/
typedef struct
{
  const char *label;

  Byte accumulator;
  Byte operand;
  bool carry_in;

  Byte expected_result;
  bool expected_carry;
  bool expected_zero;
  bool expected_overflow;
  bool expected_negative;
} ADCCase;

/*
   test_adc_case - Execute and validate one immediate ADC operation.

   Decimal-mode behavior is intentionally not tested because decimal
   arithmetic is not implemented yet.
*/
void test_adc_case (const ADCCase *test_case);

#endif /* ADC_HELPERS_H */