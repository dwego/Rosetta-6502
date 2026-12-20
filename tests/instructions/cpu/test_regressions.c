#include "test_regressions.h"
#include "test_config.h"

/*
   Regression tests for CPU bugs found while running real firmware.
*/

#define RUN(cycles, ...)                                                      \
  do                                                                          \
    {                                                                         \
      const Byte program[] = { __VA_ARGS__ };                                 \
      load_and_run (program, sizeof program, (cycles));                       \
    }                                                                         \
  while (0)

static void
test_branches_not_taken_skip_operand (void)
{
  cpu.Flag.Z = 1;
  RUN (2, INS_BNE, 0x10);
  TEST_ASSERT_EQUAL_HEX16 (0x0202, cpu.PC);

  cpu.Flag.N = 0;
  RUN (2, INS_BMI, 0x10);
  TEST_ASSERT_EQUAL_HEX16 (0x0202, cpu.PC);

  cpu.Flag.N = 1;
  RUN (2, INS_BPL, 0x10);
  TEST_ASSERT_EQUAL_HEX16 (0x0202, cpu.PC);

  cpu.Flag.V = 1;
  RUN (2, INS_BVC, 0x10);
  TEST_ASSERT_EQUAL_HEX16 (0x0202, cpu.PC);

  cpu.Flag.V = 0;
  RUN (2, INS_BVS, 0x10);
  TEST_ASSERT_EQUAL_HEX16 (0x0202, cpu.PC);
}

static void
test_asl (void)
{
  cpu.A = 0x81;
  RUN (2, INS_ASL_ACC);
  TEST_ASSERT_EQUAL_HEX8 (0x02, cpu.A);
  TEST_ASSERT_EQUAL_HEX16 (0x0201, cpu.PC);
  TEST_ASSERT_TRUE (cpu.Flag.C);

  cpu.A = 0x07;
  mem.Data[0x10] = 0x40;
  RUN (5, INS_ASL_ZP, 0x10);
  TEST_ASSERT_EQUAL_HEX8 (0x80, mem.Data[0x10]);
  TEST_ASSERT_EQUAL_HEX8 (0x07, cpu.A);
  TEST_ASSERT_TRUE (cpu.Flag.N);
}

static void
test_inc_absolute (void)
{
  mem.Data[0x0300] = 0x41;
  RUN (6, INS_INC_ABS, 0x00, 0x03);
  TEST_ASSERT_EQUAL_HEX8 (0x42, mem.Data[0x0300]);
}

static void
test_sbc (void)
{
  cpu.A = 0x05;
  cpu.Flag.C = 0;
  RUN (2, INS_SBC_IM, 0xFF);
  TEST_ASSERT_EQUAL_HEX8 (0x05, cpu.A);
  TEST_ASSERT_FALSE (cpu.Flag.C);

  cpu.X = 1;
  cpu.Flag.C = 1;
  mem.Data[0x0301] = 0x05;
  RUN (4, INS_SBC_ABSX, 0x00, 0x03);
  TEST_ASSERT_EQUAL_HEX8 (0x00, cpu.A);
}

static void
test_decimal_mode (void)
{
  cpu.Flag.D = 1;
  cpu.A = 0x09;
  cpu.Flag.C = 0;
  RUN (2, INS_ADC_IM, 0x01);
  TEST_ASSERT_EQUAL_HEX8 (0x10, cpu.A);

  cpu.A = 0x99;
  cpu.Flag.C = 0;
  RUN (2, INS_ADC_IM, 0x01);
  TEST_ASSERT_EQUAL_HEX8 (0x00, cpu.A);
  TEST_ASSERT_TRUE (cpu.Flag.C);

  cpu.A = 0x10;
  cpu.Flag.C = 1;
  RUN (2, INS_SBC_IM, 0x01);
  TEST_ASSERT_EQUAL_HEX8 (0x09, cpu.A);

  cpu.A = 0x00;
  cpu.Flag.C = 1;
  RUN (2, INS_SBC_IM, 0x01);
  TEST_ASSERT_EQUAL_HEX8 (0x99, cpu.A);
  TEST_ASSERT_FALSE (cpu.Flag.C);
}

static void
test_brk_return_address (void)
{
  RUN (7, INS_BRK);
  TEST_ASSERT_EQUAL_HEX8 (0x02, mem.Data[0x01FD]);
  TEST_ASSERT_EQUAL_HEX8 (0x02, mem.Data[0x01FC]);
}

void
test_all_regressions (void)
{
  RUN_TEST (test_branches_not_taken_skip_operand);
  RUN_TEST (test_asl);
  RUN_TEST (test_inc_absolute);
  RUN_TEST (test_sbc);
  RUN_TEST (test_decimal_mode);
  RUN_TEST (test_brk_return_address);
}
