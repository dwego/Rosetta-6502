/*
   Undocumented NMOS 6502 opcodes. Several 2600 games rely on them.
   ANE, LXA, SHA, SHX, SHY and TAS are unstable on real chips; this follows
   the behaviour seen most often.
*/
#include "illegal.h"

#include "cpu_exec.h"
#include "opcodes.h"

static void
set_nz (CPU6502 *cpu, Byte value)
{
  cpu->Flag.Z = value == 0;
  cpu->Flag.N = (value & 0x80) != 0;
}

static void
compare (CPU6502 *cpu, Byte reg, Byte value)
{
  cpu->Flag.C = reg >= value;
  set_nz (cpu, (Byte)(reg - value));
}

/* Effective address for a mode. base gets the address before indexing. */
static Word
operand_address (Bus6502 *bus, MEM6502 *memory, CPU6502 *cpu, Byte mode,
                 Word *base)
{
  Word address = 0;

  switch (mode)
    {
    case AM_IMM:
      address = cpu->PC++;
      break;
    case AM_ZP:
      address = FetchByte (bus, memory, cpu);
      break;
    case AM_ZPX:
      address = (Byte)(FetchByte (bus, memory, cpu) + cpu->X);
      break;
    case AM_ZPY:
      address = (Byte)(FetchByte (bus, memory, cpu) + cpu->Y);
      break;
    case AM_ABS:
    case AM_ABSX:
    case AM_ABSY:
      *base = FetchWord (bus, memory, cpu);
      return (Word)(*base
                    + (mode == AM_ABSX ? cpu->X : mode == AM_ABSY ? cpu->Y : 0));
    case AM_INDX:
    case AM_INDY:
      {
        Byte pointer = FetchByte (bus, memory, cpu);
        if (mode == AM_INDX)
          pointer += cpu->X;
        Byte low = cpu_read_byte (bus, memory, pointer);
        Byte high = cpu_read_byte (bus, memory, (Byte)(pointer + 1));
        *base = (Word)(high << 8 | low);
        return (Word)(*base + (mode == AM_INDY ? cpu->Y : 0));
      }
    default:
      break;
    }

  *base = address;
  return address;
}

bool
run_illegal_instruction (Bus6502 *bus, MEM6502 *memory, CPU6502 *cpu,
                         Byte opcode)
{
  const Opcode *op = &opcode_table[opcode];
  const char *name = op->name;

  if (strcmp (name, "jam") == 0)
    return false;

  Word base = 0;
  Word address = 0;
  if (op->mode != AM_IMP)
    address = operand_address (bus, memory, cpu, op->mode, &base);

  bool crossed = (address & 0xFF00) != (base & 0xFF00);
  bool indexed = op->mode == AM_ABSX || op->mode == AM_ABSY
                 || op->mode == AM_INDY;

  /* Loads pay one extra cycle for crossing a page. */
  if (indexed && crossed
      && (strcmp (name, "lax") == 0 || strcmp (name, "las") == 0
          || strcmp (name, "nop") == 0))
    spend_cycle ();

#define IS(text) (strcmp (name, text) == 0)
#define READ() cpu_read_byte (bus, memory, address)
#define WRITE(v) cpu_write (bus, memory, address, (Byte)(v))

  if (IS ("nop"))
    {
      if (op->mode != AM_IMP)
        (void)READ ();
    }
  else if (IS ("lax"))
    {
      cpu->A = cpu->X = READ ();
      set_nz (cpu, cpu->A);
    }
  else if (IS ("sax"))
    WRITE (cpu->A & cpu->X);
  else if (IS ("slo"))
    {
      Byte value = READ ();
      cpu->Flag.C = value >> 7;
      value <<= 1;
      WRITE (value);
      cpu->A |= value;
      set_nz (cpu, cpu->A);
    }
  else if (IS ("rla"))
    {
      Byte old = READ ();
      Byte value = (Byte)(old << 1 | cpu->Flag.C);
      cpu->Flag.C = old >> 7;
      WRITE (value);
      cpu->A &= value;
      set_nz (cpu, cpu->A);
    }
  else if (IS ("sre"))
    {
      Byte value = READ ();
      cpu->Flag.C = value & 1;
      value >>= 1;
      WRITE (value);
      cpu->A ^= value;
      set_nz (cpu, cpu->A);
    }
  else if (IS ("rra"))
    {
      Byte old = READ ();
      Byte value = (Byte)(old >> 1 | cpu->Flag.C << 7);
      cpu->Flag.C = old & 1;
      WRITE (value);
      ADC (cpu, value);
    }
  else if (IS ("dcp"))
    {
      Byte value = (Byte)(READ () - 1);
      WRITE (value);
      compare (cpu, cpu->A, value);
    }
  else if (IS ("isc"))
    {
      Byte value = (Byte)(READ () + 1);
      WRITE (value);
      SBC (cpu, value);
    }
  else if (IS ("sbc"))
    SBC (cpu, READ ());
  else if (IS ("anc"))
    {
      cpu->A &= READ ();
      set_nz (cpu, cpu->A);
      cpu->Flag.C = cpu->Flag.N;
    }
  else if (IS ("alr"))
    {
      cpu->A &= READ ();
      cpu->Flag.C = cpu->A & 1;
      cpu->A >>= 1;
      set_nz (cpu, cpu->A);
    }
  else if (IS ("arr"))
    {
      Byte masked = cpu->A & READ ();
      Byte result = (Byte)(masked >> 1 | cpu->Flag.C << 7);
      set_nz (cpu, result);
      cpu->Flag.V = ((result >> 6) ^ (result >> 5)) & 1;

      if (cpu->Flag.D)
        {
          if ((masked & 0x0F) + (masked & 0x01) > 5)
            result = (Byte)((result & 0xF0) | ((result + 6) & 0x0F));
          cpu->Flag.C = (masked & 0xF0) + (masked & 0x10) > 0x50;
          if (cpu->Flag.C)
            result = (Byte)(result + 0x60);
        }
      else
        cpu->Flag.C = (result >> 6) & 1;

      cpu->A = result;
    }
  else if (IS ("sbx"))
    {
      Byte value = READ ();
      Byte both = cpu->A & cpu->X;
      compare (cpu, both, value);
      cpu->X = (Byte)(both - value);
    }
  else if (IS ("ane"))
    {
      cpu->A = (Byte)((cpu->A | 0xEE) & cpu->X & READ ());
      set_nz (cpu, cpu->A);
    }
  else if (IS ("lxa"))
    {
      cpu->A = cpu->X = (Byte)((cpu->A | 0xEE) & READ ());
      set_nz (cpu, cpu->A);
    }
  else if (IS ("las"))
    {
      cpu->A = cpu->X = cpu->SP = READ () & cpu->SP;
      set_nz (cpu, cpu->A);
    }
  else /* sha, shx, shy, tas */
    {
      Byte source = IS ("shx") ? cpu->X : IS ("shy") ? cpu->Y
                                                     : cpu->A & cpu->X;
      if (IS ("tas"))
        cpu->SP = source;
      Byte value = (Byte)(source & ((base >> 8) + 1));
      if (crossed)
        address = (Word)(value << 8 | (address & 0xFF));
      WRITE (value);
    }

#undef IS
#undef READ
#undef WRITE

  spend_cycles (op->cycles);
  return true;
}
