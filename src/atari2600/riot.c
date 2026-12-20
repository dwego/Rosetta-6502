#include "riot.h"

static struct
{
  Byte ram[128];
  Byte input_a, input_b, output_a, output_b, ddr_a, ddr_b;
  QWord start;
  unsigned value, interval;
  bool flag_cleared;
} riot;

void
riot_randomize (uint32_t *state)
{
  for (size_t i = 0; i < sizeof riot.ram; i++)
    {
      *state = *state * 1103515245 + 12345;
      riot.ram[i] = (Byte)(*state >> 16);
    }
}

void
riot_reset (void)
{
  memset (&riot, 0, sizeof riot);
  riot.input_a = 0xFF;
  riot.input_b = 0x0B; /* reset and select released, colour TV */
  riot.interval = 1024;
}

Byte
riot_ram_read (Byte address)
{
  return riot.ram[address & 0x7F];
}

void
riot_ram_write (Byte address, Byte data)
{
  riot.ram[address & 0x7F] = data;
}

void
riot_set_inputs (Byte port_a, Byte port_b)
{
  riot.input_a = port_a;
  riot.input_b = port_b;
}

/* Counts down once per interval; after zero, once per cycle. */
static Byte
timer_value (QWord cycle, bool *underflow)
{
  QWord elapsed = cycle > riot.start ? cycle - riot.start : 0;
  QWord length = (QWord)riot.value * riot.interval;

  *underflow = elapsed > length;
  if (elapsed == 0)
    return (Byte)riot.value;
  if (!*underflow)
    return (Byte)(riot.value - 1 - (elapsed - 1) / riot.interval);
  return (Byte)(0xFF - (elapsed - length - 1));
}

Byte
riot_io_read (Word address, QWord cycle)
{
  bool underflow;

  if (address & 0x04)
    {
      Byte value = timer_value (cycle, &underflow);
      if (address & 0x01)
        return underflow && !riot.flag_cleared ? 0x80 : 0;
      riot.flag_cleared = underflow;
      return value;
    }

  switch (address & 0x03)
    {
    case 0:
      return (riot.input_a & (Byte)~riot.ddr_a) | (riot.output_a & riot.ddr_a);
    case 1:
      return riot.ddr_a;
    case 2:
      return (riot.input_b & (Byte)~riot.ddr_b) | (riot.output_b & riot.ddr_b);
    default:
      return riot.ddr_b;
    }
}

void
riot_io_write (Word address, Byte data, QWord cycle)
{
  if (address & 0x04)
    {
      if (address & 0x10)
        {
          static const unsigned intervals[4] = { 1, 8, 64, 1024 };
          riot.value = data;
          riot.interval = intervals[address & 0x03];
          riot.start = cycle;
          riot.flag_cleared = false;
        }
      return;
    }

  switch (address & 0x03)
    {
    case 0: riot.output_a = data; break;
    case 1: riot.ddr_a = data; break;
    case 2: riot.output_b = data; break;
    default: riot.ddr_b = data; break;
    }
}

void
riot_inspect (QWord cycle, RiotState *state)
{
  bool underflow;

  state->timer = timer_value (cycle, &underflow);
  state->interval = riot.interval;
  state->underflow = underflow;
  state->port_a
      = (riot.input_a & (Byte)~riot.ddr_a) | (riot.output_a & riot.ddr_a);
  state->port_b
      = (riot.input_b & (Byte)~riot.ddr_b) | (riot.output_b & riot.ddr_b);
  state->ddr_a = riot.ddr_a;
  state->ddr_b = riot.ddr_b;
}
