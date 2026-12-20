/*
   Atari 2600: 6507 (13 address lines), TIA, RIOT and a cartridge.

   The CPU core runs whole instructions, so the machine tells the chips when
   each access happens: a store writes on its last cycle.
*/
#include "atari2600.h"

#include "cart.h"
#include "console.h"
#include "cpu_exec.h"
#include "machine.h"
#include "opcodes.h"
#include "riot.h"
#include "tia.h"

#include <stdarg.h>
#include <sys/stat.h>

#define CYCLES_PER_LINE (TIA_LINE_CLOCKS / 3)
#define NTSC_CPU_HZ 1193182.0
#define PAL_CPU_HZ 1182298.0

static CPU6502 cpu;
static MEM6502 mem;
static Bus6502 bus;
static QWord access_cycle;

static Atari2600Options options = { .break_address = -1 };
static char rom_path[1024];
static time_t rom_time;

static Byte ram_written[128];
static bool ram_reported[128];
static int warnings;
static QWord frame_number;
static int last_lines;
static QWord hmove_cycle;
static bool hmove_seen;
static Word instruction_pc;
static bool paused, break_skip, halted;
static const Observer *observer;

/* ---- Warnings ---- */

static void
report (const char *format, ...)
{
  bool print = options.warnings && warnings < 40;
  bool observed = observer != NULL && observer->warning != NULL;

  if (!print && !observed)
    return;

  char text[160];
  va_list arguments;
  va_start (arguments, format);
  vsnprintf (text, sizeof text, format, arguments);
  va_end (arguments);

  if (observed)
    {
      char full[200];
      snprintf (full, sizeof full, "PC $%04X line %d: %s", instruction_pc,
                tia_line (), text);
      observer->warning (observer->context, full);
    }

  if (!print)
    return;

  fprintf (stderr, "warning: frame %llu, line %d, PC $%04X: %s\n",
           (unsigned long long)frame_number, tia_line (), instruction_pc, text);

  if (++warnings == 40)
    fprintf (stderr, "warning: further warnings suppressed\n");
}

/* ---- Bus ---- */

static Byte
read_device (Word address)
{

  if (address & 0x1000)
    return cart_read (address);

  if (!(address & 0x0080))
    {
      tia_run_to (access_cycle * 3);
      return tia_read ((Byte)address);
    }

  if (address & 0x0200)
    return riot_io_read (address, access_cycle);

  int cell = address & 0x7F;
  if (!ram_written[cell] && !ram_reported[cell])
    {
      ram_reported[cell] = true;
      report ("reading $%02X before writing it (garbage on a real console)",
            cell + 0x80);
    }
  return riot_ram_read ((Byte)address);
}

static void
check_motion (Byte reg)
{
  /* Start-up code clears every register, HMOVE included. */
  if (frame_number == 0)
    return;

  if (reg == 0x2A) /* HMOVE */
    {
      unsigned cycle = (unsigned)(access_cycle % CYCLES_PER_LINE);
      if (cycle > 3 && cycle < 73)
        report ("HMOVE at cycle %u of the line; use it right after WSYNC", cycle);
      hmove_cycle = access_cycle;
      hmove_seen = true;
    }
  else if (hmove_seen && ((reg >= 0x20 && reg <= 0x24) || reg == 0x2B)
           && access_cycle - hmove_cycle < 24)
    report ("changing motion registers less than 24 cycles after HMOVE");
}

static void
write_device (Word address, Byte data)
{

  if (address & 0x1000)
    {
      if (!cart_write (address, data))
        report ("write to ROM at $%04X ignored", address | 0xE000);
    }
  else if (!(address & 0x0080))
    {
      tia_run_to (access_cycle * 3);
      check_motion (address & 0x3F);
      cart_snoop_write (address, data);
      tia_write ((Byte)address, data);
    }
  else if (address & 0x0200)
    riot_io_write (address, data, access_cycle);
  else
    {
      ram_written[address & 0x7F] = 1;
      riot_ram_write ((Byte)address, data);
    }
}

/* Tell the observer which device a 13-bit address selected. */
static void
observe_access (Word address, Byte data, bool write)
{
  if (observer == NULL || observer->access == NULL)
    return;

  AccessTarget target = ACCESS_TO_ROM;
  unsigned index = address & 0x0FFF;

  if (!(address & 0x1000))
    {
      if (!(address & 0x0080))
        {
          target = ACCESS_TO_REGISTER;
          index = address & (write ? 0x3F : 0x0F);
        }
      else if (address & 0x0200)
        {
          target = ACCESS_TO_IO;
          index = address & 0x1F;
        }
      else
        {
          target = ACCESS_TO_RAM;
          index = address & 0x7F;
        }
    }

  observer->access (observer->context, target, index, data, write);
}

static Byte
read_bus (void *context, Word address)
{
  (void)context;
  address &= 0x1FFF;

  Byte data = read_device (address);
  observe_access (address, data, false);
  return data;
}

static void
write_bus (void *context, Word address, Byte data)
{
  (void)context;
  address &= 0x1FFF;

  write_device (address, data);
  observe_access (address, data, true);
}

/* ---- Inspection ---- */

void
atari2600_observe (const Observer *new_observer)
{
  observer = new_observer;
}

const CPU6502 *
atari2600_cpu (void)
{
  return &cpu;
}

void
atari2600_status (Atari2600Status *status)
{
  status->frame = frame_number;
  status->line = tia_line ();
  status->column = tia_column ();
  status->lines = tia_frame_lines ();
  status->bank = cart_bank ();
  status->paused = paused;
  status->halted = halted;
  status->pal = options.pal;
}

Byte
atari2600_peek (Word address)
{
  address &= 0x1FFF;
  if (address & 0x1000)
    return cart_peek (address);
  if ((address & 0x0280) == 0x0080)
    return riot_ram_read ((Byte)address);
  return 0;
}

int
atari2600_warning_count (void)
{
  return warnings;
}

/* ---- Debugger ---- */

static void
print_instruction (void)
{
  Byte bytes[3];
  char text[32];

  for (int i = 0; i < 3; i++)
    bytes[i] = atari2600_peek ((Word)(cpu.PC + i));
  disassemble (cpu.PC, bytes, text, sizeof text);

  printf ("%04X  %-14s A=%02X X=%02X Y=%02X SP=%02X P=%02X  line %3d cycle "
          "%2u bank %d\n",
          cpu.PC, text, cpu.A, cpu.X, cpu.Y, cpu.SP, cpu.PS, tia_line (),
          (unsigned)(total_cycles_executed % CYCLES_PER_LINE), cart_bank ());
}

static void
print_state (void)
{
  char text[256];
  tia_describe (text, sizeof text);
  printf ("--- frame %llu (%d lines)\n%s\n", (unsigned long long)frame_number,
          tia_frame_lines (), text);

  for (int row = 0; row < 8; row++)
    {
      printf ("%02X:", 0x80 + row * 16);
      for (int column = 0; column < 16; column++)
        printf (" %02X", riot_ram_read ((Byte)(row * 16 + column)));
      putchar ('\n');
    }

  print_instruction ();
  fflush (stdout);
}

/* ---- Power and frames ---- */

void
atari2600_configure (const Atari2600Options *new_options)
{
  options = *new_options;
  tia_set_pal (options.pal);
  tia_set_phosphor (options.phosphor);

  atari2600_machine.sample_rate = options.pal ? 31113 : TIA_SAMPLE_RATE;
  atari2600_machine.height
      = options.full_frame ? (options.pal ? 312 : 262)
                           : (options.pal ? 250 : TIA_VISIBLE_LINES);
  atari2600_machine.display_height = atari2600_machine.height;
}

bool
atari2600_insert (const Byte *image, size_t size)
{
  if (!cart_insert (image, size, options.mapper))
    return false;

  tia_reset ();
  tia_set_paddle (options.paddle, 128);
  riot_reset ();
  mem.read = read_bus;
  mem.write = write_bus;
  total_cycles_executed = 0;
  access_cycle = 0;
  memset (ram_written, 0, sizeof ram_written);
  memset (ram_reported, 0, sizeof ram_reported);
  warnings = 0;
  frame_number = 0;
  last_lines = 0;
  hmove_seen = false;
  halted = false;
  resetCPU (&cpu, &mem);

  if (options.random_memory)
    {
      uint32_t state = options.seed;
      riot_randomize (&state);
      cpu.A = (Byte)(state >> 8);
      cpu.X = (Byte)(state >> 16);
      cpu.Y = (Byte)(state >> 24);
      cpu.SP = (Byte)(state >> 4);
    }

  if (observer != NULL && observer->reset != NULL)
    observer->reset (observer->context);

  return true;
}

bool
atari2600_load (const char *filename)
{
  static Byte image[512 * 1024 + 1];
  FILE *file = fopen (filename, "rb");

  if (file == NULL)
    {
      perror ("Error opening cartridge");
      return false;
    }

  size_t size = fread (image, 1, sizeof image, file);
  fclose (file);

  if (filename != rom_path)
    snprintf (rom_path, sizeof rom_path, "%s", filename);
  struct stat info;
  rom_time = stat (filename, &info) == 0 ? info.st_mtime : 0;

  return atari2600_insert (image, size);
}

static void
reload_if_changed (void)
{
  struct stat info;

  if (stat (rom_path, &info) == 0 && info.st_mtime != rom_time
      && info.st_size > 0 && atari2600_load (rom_path))
    printf ("Reloaded %s\n", rom_path);
}

/* One instruction, keeping the chips in step. False when the CPU jams. */
static bool
step (void)
{
  instruction_pc = cpu.PC;
  Byte opcode = atari2600_peek (cpu.PC);
  access_cycle = total_cycles_executed + opcode_table[opcode].cycles;

  if (options.trace > 0)
    {
      options.trace--;
      print_instruction ();
    }

  QWord before = total_cycles_executed;
  int line = tia_line ();

  if (!run_cpu_instruction (&bus, &mem, &cpu))
    {
      cpu.PC = instruction_pc;
      print_state ();
      return false;
    }

  QWord executed = total_cycles_executed;

  /* WSYNC holds the CPU until the next scanline starts. */
  if (tia_take_wsync ())
    total_cycles_executed = (total_cycles_executed + CYCLES_PER_LINE - 1)
                            / CYCLES_PER_LINE * CYCLES_PER_LINE;

  tia_run_to (total_cycles_executed * 3);

  if (observer != NULL && observer->instruction != NULL)
    observer->instruction (observer->context, opcode, line,
                           (unsigned)(executed - before),
                           (unsigned)(total_cycles_executed - executed));
  return true;
}

static void
finish_frame (void)
{
  int lines = tia_frame_lines ();
  int expected = options.pal ? 312 : 262;

  frame_number++;
  if (observer != NULL && observer->frame != NULL)
    observer->frame (observer->context);
  /* The first frames are still settling. */
  if (frame_number > 3 && lines != expected && lines != last_lines)
    {
      report ("frame has %d scanlines, %s expects %d", lines,
              options.pal ? "PAL" : "NTSC", expected);
      last_lines = lines; /* report each wrong count once */
    }

  if (options.watch && frame_number % 30 == 0)
    reload_if_changed ();
}

static bool
run_frame (void)
{
  if (paused)
    return true;
  if (halted)
    return false;

  /* Stop at the next VSYNC, or after about two frames without one. */
  QWord limit = total_cycles_executed + 2 * TIA_MAX_LINES * CYCLES_PER_LINE;

  while (total_cycles_executed < limit)
    {
      if ((int)cpu.PC == options.break_address && !break_skip)
        {
          printf ("Breakpoint\n");
          print_state ();
          paused = true;
          return true;
        }
      break_skip = false;

      if (!step ())
        {
          halted = true;
          return false;
        }

      if (tia_take_frame ())
        {
          finish_frame ();
          break;
        }
    }

  return true;
}

/* P pause, F one frame, G one scanline, B one instruction, T state, R reload */
static void
command (char key)
{
  if (key == 'p')
    {
      paused = !paused;
      break_skip = true;
      puts (paused ? "Paused: F frame, G line, B instruction, T state"
                   : "Running");
      if (paused)
        print_state ();
    }
  else if (key == 't')
    print_state ();
  else if (key == 'r')
    {
      if (atari2600_load (rom_path))
        printf ("Reloaded %s\n", rom_path);
    }
  else if (paused && !halted && (key == 'b' || key == 'g' || key == 'f'))
    {
      int line = tia_line ();
      bool frame = false;

      do
        {
          if (!step ())
            {
              halted = true;
              break;
            }
          frame = tia_take_frame ();
          if (frame)
            finish_frame ();
        }
      while (key == 'f' ? !frame : key == 'g' && tia_line () == line);

      print_instruction ();
    }

  fflush (stdout);
}

static void
render (uint32_t *pixels)
{
  int first = options.full_frame ? 0 : TIA_FIRST_LINE;

  if (paused || halted)
    tia_render_live (pixels, first, atari2600_machine.height);
  else
    tia_render_lines (pixels, first, atari2600_machine.height);
}

static double
frame_seconds (void)
{
  int lines = tia_frame_lines ();

  /* A real TV only locks near the standard rate. */
  if (lines < 200 || lines > 320)
    lines = options.pal ? 312 : 262;
  return lines * CYCLES_PER_LINE / (options.pal ? PAL_CPU_HZ : NTSC_CPU_HZ);
}

static size_t
audio (int16_t *samples, size_t max)
{
  size_t count = tia_audio (samples, max);
  return paused ? 0 : count;
}

/* Player 0 is the high nibble; a pressed direction reads as 0. */
static Byte
joystick (Byte pad)
{
  Byte value = 0x0F;

  if (pad & PAD_UP)
    value &= (Byte)~0x01;
  if (pad & PAD_DOWN)
    value &= (Byte)~0x02;
  if (pad & PAD_LEFT)
    value &= (Byte)~0x04;
  if (pad & PAD_RIGHT)
    value &= (Byte)~0x08;
  return value;
}

static void
set_input (const Input *input)
{
  Byte ports = (Byte)(joystick (input->pad[0]) << 4 | joystick (input->pad[1]));
  Byte switches = input->black_white ? 0x03 : 0x0B;

  if ((input->pad[0] | input->pad[1]) & PAD_START)
    switches &= (Byte)~0x01; /* game reset */
  if ((input->pad[0] | input->pad[1]) & PAD_SELECT)
    switches &= (Byte)~0x02; /* game select */
  if (input->hard[0])
    switches |= 0x40;
  if (input->hard[1])
    switches |= 0x80;

  if (options.paddle)
    {
      tia_set_paddle (true, input->paddle);
      if (input->paddle_button)
        ports &= (Byte)~0x80;
    }

  riot_set_inputs (ports, switches);
  tia_set_fire (input->pad[0] & PAD_A, input->pad[1] & PAD_A);
}

Machine atari2600_machine = {
  .title = "Atari 2600",
  .width = TIA_WIDTH,
  .height = TIA_VISIBLE_LINES,
  .display_width = TIA_WIDTH * 2, /* TIA pixels are wide */
  .display_height = TIA_VISIBLE_LINES,
  .sample_rate = TIA_SAMPLE_RATE,
  .run_frame = run_frame,
  .frame_seconds = frame_seconds,
  .render = render,
  .set_input = set_input,
  .audio = audio,
  .command = command,
};
