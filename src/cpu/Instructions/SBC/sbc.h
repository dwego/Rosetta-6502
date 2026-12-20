#ifndef SBC_H
#define SBC_H

#include "bus.h"
#include "config.h"
#include "cpu6502.h"
#include "mem6502.h"
#include "../ADC/adc.h"

/*
   This is a header file for the SBC (Subtract with Carry) instruction for MOS
   Technology 6502. SBC subtracts a value and the inverse of the carry flag
   from the Accumulator register (A). The instruction performs A = A + (~value)
   + Carry. For more information about the instructions, refer to
   Instructions.MD
*/

/*
   Core subtraction shared by every addressing mode.
*/

static inline void
SBC (CPU6502 *cpu, Byte value)
{
  Byte accumulator = cpu->A;
  Byte carry_in = cpu->Flag.C;
  Byte decimal = cpu->Flag.D;

  /* Flags are the same in both modes: binary A + ~value + C. */
  cpu->Flag.D = 0;
  ADC (cpu, (Byte)~value);
  cpu->Flag.D = decimal;

  if (decimal)
    {
      int low = (accumulator & 0x0F) - (value & 0x0F) + carry_in - 1;
      if (low < 0)
        low = ((low - 6) & 0x0F) - 0x10;

      int result = (accumulator & 0xF0) - (value & 0xF0) + low;
      if (result < 0)
        result -= 0x60;

      cpu->A = (Byte)result;
    }
}

/*
   SBC_IM - Subtract Immediate value and the inverse of carry flag from the
   Accumulator. This function fetches a byte from memory, performs A = A +
   (~value) + Carry, then sets the status flags.
*/

static inline void
SBC_IM (Bus6502 *bus, MEM6502 *memory, CPU6502 *cpu)
{
  Byte Value = FetchByte (bus, memory, cpu);
  SBC (cpu, Value);
  spend_cycles (2);
}

/*
   SBC_ZP - Subtract value from Zero Page and the inverse of carry flag from
   the Accumulator. This function fetches a zero-page address from memory,
   reads the value at that address, performs A = A + (~value) + Carry, then
   sets the status flags.
*/

static inline void
SBC_ZP (Bus6502 *bus, MEM6502 *memory, CPU6502 *cpu)
{
  Byte ZeroPageAddr = FetchByte (bus, memory, cpu);
  cpu_read (bus, memory, ZeroPageAddr);
  Byte Value = bus->data;
  SBC (cpu, Value);
  spend_cycles (3);
}

/*
   SBC_ZPX - Subtract value from Zero Page with X Offset and the inverse of
   carry flag from the Accumulator. This function fetches a zero-page address
   from memory, adds the X register, reads the value at the resulting address,
   performs A = A + (~value) + Carry, then sets the status flags.
*/

static inline void
SBC_ZPX (Bus6502 *bus, MEM6502 *memory, CPU6502 *cpu)
{
  Byte ZeroPageAddr = FetchByte (bus, memory, cpu);
  ZeroPageAddr += cpu->X;

  cpu_read (bus, memory, ZeroPageAddr);
  Byte Value = bus->data;
  SBC (cpu, Value);
  spend_cycles (4);
}

/*
   SBC_ABS - Subtract value from Absolute address and the inverse of carry flag
   from the Accumulator. This function fetches an absolute address from memory,
   reads the value at that address, performs A = A + (~value) + Carry, then
   sets the status flags.
*/

static inline void
SBC_ABS (Bus6502 *bus, MEM6502 *memory, CPU6502 *cpu)
{
  Word Absolute = FetchWord (bus, memory, cpu);

  cpu_read (bus, memory, Absolute);
  Byte Value = bus->data;
  SBC (cpu, Value);
  spend_cycles (4);
}

/*
   SBC_ABSX - Subtract value from Absolute address with X Offset and the
   inverse of carry flag from the Accumulator. This function fetches an
   absolute address from memory, adds the X register, reads the value at the
   resulting address, performs A = A + (~value) + Carry, then sets the status
   flags.
*/

static inline void
SBC_ABSX (Bus6502 *bus, MEM6502 *memory, CPU6502 *cpu)
{
  Word Absolute = FetchWord (bus, memory, cpu);
  Word NewAddress = Absolute + cpu->X;

  if ((NewAddress & 0xFF00) != (Absolute & 0xFF00))
    {
      
      spend_cycle ();
    }

  cpu_read (bus, memory, NewAddress);
  Byte Value = bus->data;
  SBC (cpu, Value);
  spend_cycles (4);
}

/*
   SBC_ABSY - Subtract value from Absolute address with Y Offset and the
   inverse of carry flag from the Accumulator. This function fetches an
   absolute address from memory, adds the Y register, reads the value at the
   resulting address, performs A = A + (~value) + Carry, then sets the status
   flags.
*/

static inline void
SBC_ABSY (Bus6502 *bus, MEM6502 *memory, CPU6502 *cpu)
{
  Word Absolute = FetchWord (bus, memory, cpu);
  Word NewAddress = Absolute + cpu->Y;

  if ((NewAddress & 0xFF00) != (Absolute & 0xFF00))
    {
      
      spend_cycle ();
    }

  cpu_read (bus, memory, NewAddress);
  Byte Value = bus->data;
  SBC (cpu, Value);
  spend_cycles (4);
}

/*
   SBC_INDX - Subtract using (Indirect, X) addressing mode.
   In this mode, the operand is a zero-page base address. The X register is
   added to this base address (wrapping in zero page) to get a new zero-page
   location. The two bytes read from that location form the effective 16-bit
   address.
*/

static inline void
SBC_INDX (Bus6502 *bus, MEM6502 *memory, CPU6502 *cpu)
{
  Byte zp = FetchByte (bus, memory, cpu);
  zp += cpu->X; // zero-page wrap
  Byte lo = cpu_read_byte (bus, memory, zp);
  Byte hi = cpu_read_byte (bus, memory, (Byte)(zp + 1));
  Word addr = (hi << 8) | lo;

  cpu_read (bus, memory, addr);
  Byte Value = bus->data;
  SBC (cpu, Value);
  spend_cycles (6);
}

/*
   SBC_INDY - Subtract using (Indirect), Y addressing mode.
   The operand is a zero-page pointer to a 16-bit base address.
   The Y register is added to this base address to form the effective
   target address. The byte from that address is subtracted from A with Carry.
*/

static inline void
SBC_INDY (Bus6502 *bus, MEM6502 *memory, CPU6502 *cpu)
{
  Byte zp = FetchByte (bus, memory, cpu);
  Byte lo = cpu_read_byte (bus, memory, zp);
  Byte hi = cpu_read_byte (bus, memory, (Byte)(zp + 1));
  Word base = (hi << 8) | lo;
  Word addr = base + cpu->Y;

  if ((base & 0xFF00) != (addr & 0xFF00)) // page crossed
    {
      
      spend_cycle ();
    }

  cpu_read (bus, memory, addr);
  Byte Value = bus->data;
  SBC (cpu, Value);
  spend_cycles (5);
}

#endif // SBC_H
