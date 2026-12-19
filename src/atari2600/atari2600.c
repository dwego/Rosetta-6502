/*
   Atari 2600: 6507 (13 address lines), TIA, RIOT and a cartridge.

   The CPU core runs whole instructions, so the machine tells the chips when
   each access happens: a store writes on its last cycle.
*/
#include "atari2600.h"

#include "console.h"
#include "cpu_exec.h"
#include "machine.h"
#include "riot.h"
#include "tia.h"

#define CYCLES_PER_LINE (TIA_LINE_CLOCKS / 3)

/* Cycles of each documented opcode. */
static const Byte opcode_cycles[256] = {
  7, 6, 0, 0, 0, 3, 5, 0, 3, 2, 2, 0, 0, 4, 6, 0,
  2, 5, 0, 0, 0, 4, 6, 0, 2, 4, 0, 0, 0, 4, 7, 0,
  6, 6, 0, 0, 3, 3, 5, 0, 4, 2, 2, 0, 4, 4, 6, 0,
  2, 5, 0, 0, 0, 4, 6, 0, 2, 4, 0, 0, 0, 4, 7, 0,
  6, 6, 0, 0, 0, 3, 5, 0, 3, 2, 2, 0, 3, 4, 6, 0,
  2, 5, 0, 0, 0, 4, 6, 0, 2, 4, 0, 0, 0, 4, 7, 0,
  6, 6, 0, 0, 0, 3, 5, 0, 4, 2, 2, 0, 5, 4, 6, 0,
  2, 5, 0, 0, 0, 4, 6, 0, 2, 4, 0, 0, 0, 4, 7, 0,
  0, 6, 0, 0, 3, 3, 3, 0, 2, 0, 2, 0, 4, 4, 4, 0,
  2, 6, 0, 0, 4, 4, 4, 0, 2, 5, 2, 0, 0, 5, 0, 0,
  2, 6, 2, 0, 3, 3, 3, 0, 2, 2, 2, 0, 4, 4, 4, 0,
  2, 5, 0, 0, 4, 4, 4, 0, 2, 4, 2, 0, 4, 4, 4, 0,
  2, 6, 0, 0, 3, 3, 5, 0, 2, 2, 2, 0, 4, 4, 6, 0,
  2, 5, 0, 0, 0, 4, 6, 0, 2, 4, 0, 0, 0, 4, 7, 0,
  2, 6, 0, 0, 3, 3, 5, 0, 2, 2, 2, 0, 4, 4, 6, 0,
  2, 5, 0, 0, 0, 4, 6, 0, 2, 4, 0, 0, 0, 4, 7, 0
};

static CPU6502 cpu;
static MEM6502 mem;
static Bus6502 bus;
static Byte cartridge[32768];
static size_t cartridge_size;
static size_t bank_offset;
static QWord access_cycle;

/* Touching one of these addresses switches the 4 KiB bank. */
static void
switch_bank (Word address)
{
  int first, banks;

  switch (cartridge_size)
    {
    case 8192: first = 0x0FF8; banks = 2; break;
    case 16384: first = 0x0FF6; banks = 4; break;
    case 32768: first = 0x0FF4; banks = 8; break;
    default: return;
    }

  int bank = (address & 0x0FFF) - first;
  if (bank >= 0 && bank < banks)
    bank_offset = (size_t)bank * 4096;
}

static Byte
cartridge_byte (Word address)
{
  if (cartridge_size == 2048)
    return cartridge[address & 0x07FF];
  return cartridge[bank_offset + (address & 0x0FFF)];
}

static Byte
read_bus (void *context, Word address)
{
  (void)context;
  address &= 0x1FFF;

  if (address & 0x1000)
    {
      switch_bank (address);
      return cartridge_byte (address);
    }

  if (!(address & 0x0080))
    {
      tia_run_to (access_cycle * 3);
      return tia_read ((Byte)address);
    }

  if (address & 0x0200)
    return riot_io_read (address, access_cycle);

  return riot_ram_read ((Byte)address);
}

static void
write_bus (void *context, Word address, Byte data)
{
  (void)context;
  address &= 0x1FFF;

  if (address & 0x1000)
    switch_bank (address);
  else if (!(address & 0x0080))
    {
      tia_run_to (access_cycle * 3);
      tia_write ((Byte)address, data);
    }
  else if (address & 0x0200)
    riot_io_write (address, data, access_cycle);
  else
    riot_ram_write ((Byte)address, data);
}

Byte
atari2600_peek (Word address)
{
  return read_bus (NULL, address);
}

bool
atari2600_insert (const Byte *image, size_t size)
{
  if (size != 2048 && size != 4096 && size != 8192 && size != 16384
      && size != 32768)
    {
      fprintf (stderr, "Unsupported cartridge size: %zu bytes\n", size);
      return false;
    }

  memcpy (cartridge, image, size);
  cartridge_size = size;
  /* Banked games start in the last bank. */
  bank_offset = size > 4096 ? size - 4096 : 0;

  tia_reset ();
  riot_reset ();
  mem.read = read_bus;
  mem.write = write_bus;
  total_cycles_executed = 0;
  access_cycle = 0;
  resetCPU (&cpu, &mem);
  return true;
}

bool
atari2600_load (const char *filename)
{
  static Byte image[sizeof cartridge + 1];
  FILE *file = fopen (filename, "rb");

  if (file == NULL)
    {
      perror ("Error opening cartridge");
      return false;
    }

  size_t size = fread (image, 1, sizeof image, file);
  fclose (file);
  return atari2600_insert (image, size);
}

static bool
run_frame (void)
{
  /* Stop at the next VSYNC, or after about two frames without one. */
  QWord limit = total_cycles_executed + 2 * TIA_MAX_LINES * CYCLES_PER_LINE;

  while (total_cycles_executed < limit)
    {
      Word pc = cpu.PC;
      Byte opcode = pc & 0x1000 ? cartridge_byte (pc) : riot_ram_read ((Byte)pc);
      access_cycle = total_cycles_executed + opcode_cycles[opcode];

      if (!run_cpu_instruction (&bus, &mem, &cpu))
        {
          fprintf (stderr,
                   "CPU halted at $%04X: A=%02X X=%02X Y=%02X SP=%02X P=%02X\n",
                   pc, cpu.A, cpu.X, cpu.Y, cpu.SP, cpu.PS);
          return false;
        }

      /* WSYNC holds the CPU until the next scanline starts. */
      if (tia_take_wsync ())
        total_cycles_executed = (total_cycles_executed + CYCLES_PER_LINE - 1)
                                / CYCLES_PER_LINE * CYCLES_PER_LINE;

      tia_run_to (total_cycles_executed * 3);
      if (tia_take_frame ())
        break;
    }

  return true;
}

static void
set_buttons (Byte buttons)
{
  Byte joystick = 0xFF;
  Byte switches = 0x0B;

  /* Player 0 is the high nibble; a pressed direction reads as 0. */
  if (buttons & PAD_UP)
    joystick &= (Byte)~0x10;
  if (buttons & PAD_DOWN)
    joystick &= (Byte)~0x20;
  if (buttons & PAD_LEFT)
    joystick &= (Byte)~0x40;
  if (buttons & PAD_RIGHT)
    joystick &= (Byte)~0x80;
  if (buttons & PAD_START)
    switches &= (Byte)~0x01; /* game reset */
  if (buttons & PAD_SELECT)
    switches &= (Byte)~0x02; /* game select */

  riot_set_inputs (joystick, switches);
  tia_set_fire (buttons & PAD_A);
}

const Machine atari2600_machine = {
  .title = "Atari 2600",
  .width = TIA_WIDTH,
  .height = TIA_VISIBLE_LINES,
  .display_width = TIA_WIDTH * 2, /* TIA pixels are wide */
  .display_height = TIA_VISIBLE_LINES,
  .sample_rate = TIA_SAMPLE_RATE,
  .run_frame = run_frame,
  .render = tia_render,
  .set_buttons = set_buttons,
  .audio = tia_audio,
};
