/* What the monitor needs to know about the Atari 2600. */
#include "monitor.h"

#include "atari2600.h"
#include "cart.h"
#include "riot.h"

static const char *
register_name (unsigned reg)
{
  static const char *const names[] = {
    "VSYNC",  "VBLANK", "WSYNC",  "RSYNC",  "NUSIZ0", "NUSIZ1", "COLUP0",
    "COLUP1", "COLUPF", "COLUBK", "CTRLPF", "REFP0",  "REFP1",  "PF0",
    "PF1",    "PF2",    "RESP0",  "RESP1",  "RESM0",  "RESM1",  "RESBL",
    "AUDC0",  "AUDC1",  "AUDF0",  "AUDF1",  "AUDV0",  "AUDV1",  "GRP0",
    "GRP1",   "ENAM0",  "ENAM1",  "ENABL",  "HMP0",   "HMP1",   "HMM0",
    "HMM1",   "HMBL",   "VDELP0", "VDELP1", "VDELBL", "RESMP0", "RESMP1",
    "HMOVE",  "HMCLR",  "CXCLR",
  };

  return reg < sizeof names / sizeof names[0] ? names[reg] : "-";
}

/* The 6507 has 13 address lines; A12 selects the cartridge. */
static AccessTarget
decode (Word address, unsigned *index)
{
  address &= 0x1FFF;
  if (address & 0x1000)
    {
      *index = address & 0x0FFF;
      return ACCESS_TO_ROM;
    }
  if (!(address & 0x0080))
    {
      *index = address & 0x3F;
      return ACCESS_TO_REGISTER;
    }
  if (address & 0x0200)
    {
      *index = address & 0x1F;
      return ACCESS_TO_IO;
    }
  *index = address & 0x7F;
  return ACCESS_TO_RAM;
}

static void
status (MonitorStatus *out)
{
  Atari2600Status machine;
  RiotState riot;

  atari2600_status (&machine);
  riot_inspect (total_cycles_executed, &riot);

  *out = (MonitorStatus){ .frame = machine.frame,
                          .line = machine.line,
                          .column = machine.column,
                          .lines = machine.lines,
                          .bank = machine.bank,
                          .paused = machine.paused,
                          .halted = machine.halted,
                          .cycles_per_line = 76,
                          .timer = riot.timer,
                          .timer_interval = riot.interval,
                          .timer_underflow = riot.underflow,
                          .port_a = riot.port_a,
                          .port_b = riot.port_b,
                          .ddr_a = riot.ddr_a,
                          .ddr_b = riot.ddr_b };
}

const MonitorTarget monitor_atari2600 = {
  .name = "Atari 2600",
  .ram_base = 0x80,
  .ram_size = 128,
  .register_count = 45,
  .register_name = register_name,
  .decode = decode,
  .rom = cart_image,
  .cpu = atari2600_cpu,
  .peek = atari2600_peek,
  .status = status,
  .observe = atari2600_observe,
  .layout = cart_layout,
  .bank_mapped = cart_bank_mapped,
};
