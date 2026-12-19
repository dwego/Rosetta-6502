/* Harness for the functional test: flat 64 KiB RAM, no ROM or MMIO map. */
#include "cpu_exec.h"

void cpu_read (Bus6502 *bus, const MEM6502 *memory, Word address)
{
  bus->data = memory->Data[address];
}

void cpu_write (Bus6502 *bus, MEM6502 *memory, Word address, Byte data)
{
  bus->data = data;
  memory->Data[address] = data;
}

int
main (int argc, char **argv)
{
  static Byte ram[65536];
  MEM6502 mem = { ram };
  Bus6502 bus = { 0 };
  CPU6502 cpu = { .PC = 0x0400, .SP = 0xFD };
  cpu.PS = 0x24;

  FILE *file = argc > 1 ? fopen (argv[1], "rb") : NULL;
  if (file == NULL || fread (ram, 1, sizeof ram, file) != sizeof ram)
    return 2;
  fclose (file);

  /* The test reports failure and success by jumping to itself. */
  Word previous;
  do
    {
      previous = cpu.PC;
      if (!run_cpu_instruction (&bus, &mem, &cpu))
        break;
    }
  while (cpu.PC != previous);

  bool passed = cpu.PC == 0x3469;
  printf ("%s at $%04X (test case $%02X)\n", passed ? "PASS" : "FAIL", cpu.PC,
          ram[0x200]);
  return passed ? 0 : 1;
}
