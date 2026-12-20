/* The Rosetta fantasy console: see docs/hardware.md. */
#include "rosetta.h"

#include "console.h"
#include "cpu_exec.h"
#include "cpu_interrupts.h"
#include "loader.h"
#include "machine.h"
#include "memory_map.h"
#include "mmio.h"
#include "video.h"

#define SAMPLE_RATE 44100

static CPU6502 cpu;
static MEM6502 mem;
static Bus6502 bus;
static QWord cycles_per_frame;
static QWord frame_end;

bool
rosetta_start (const RosettaOptions *options)
{
  if (options->mmio_file == NULL)
    mmio_load_defaults ();
  else if (!mmio_load_config (options->mmio_file))
    return false;

  initializeMem6502 (&mem);

  Word load_addr = options->load_addr_given
                       ? options->load_addr
                       : default_load_address (options->bin_file);

  if (!load_binary_to_memory (&mem, options->bin_file, load_addr))
    {
      freeMem6502 (&mem);
      return false;
    }

  /* Keep the firmware's own reset vector; only fill it in when missing. */
  if (mem.Data[RESET_VECTOR] == 0 && mem.Data[RESET_VECTOR + 1] == 0)
    set_reset_vector (&mem, load_addr);

  resetCPU (&cpu, &mem);
  ppu_install_font (&mem.Data[CHARSET_BASE]);
  cycles_per_frame = (QWord)(options->mhz * 1e6 / 60);
  frame_end = total_cycles_executed;
  return true;
}

MEM6502
rosetta_memory (void)
{
  return mem;
}

void
rosetta_stop (void)
{
  freeMem6502 (&mem);
}

static bool
run_frame (void)
{
  /* Each frame starts with the vertical blank. */
  console.frame++;
  if (console.ctrl & CTRL_VBLANK_NMI)
    cpu_pulse_nmi (&cpu);

  frame_end += cycles_per_frame;

  while (!mmio_exit_requested && total_cycles_executed < frame_end)
    {
      cpu_handle_pending_interrupt (&bus, &mem, &cpu);

      Word pc = cpu.PC;
      if (!run_cpu_instruction (&bus, &mem, &cpu))
        {
          fprintf (stderr,
                   "CPU halted at $%04X: A=%02X X=%02X Y=%02X SP=%02X P=%02X\n",
                   pc, cpu.A, cpu.X, cpu.Y, cpu.SP, cpu.PS);
          return false;
        }
    }

  return true;
}

static void
render (uint32_t *pixels)
{
  ppu_render (&mem.Data[CHARSET_BASE], console.ctrl & CTRL_TILE_MODE, pixels);
}

static void
set_input (const Input *input)
{
  console.pad = input->pad[0];
}

static size_t
audio (int16_t *samples, size_t max)
{
  static unsigned phase = 0;
  unsigned frequency = console_tone ();
  size_t count = SAMPLE_RATE / 60;

  if (count > max)
    count = max;

  for (size_t i = 0; i < count; i++)
    {
      phase = (phase + frequency) % SAMPLE_RATE;
      samples[i] = frequency == 0 ? 0 : phase < SAMPLE_RATE / 2 ? 3000 : -3000;
    }

  return count;
}

const Machine rosetta_machine = {
  .title = "Rosetta-6502",
  .width = SCREEN_WIDTH,
  .height = SCREEN_HEIGHT,
  .display_width = SCREEN_WIDTH,
  .display_height = SCREEN_HEIGHT,
  .sample_rate = SAMPLE_RATE,
  .run_frame = run_frame,
  .render = render,
  .set_input = set_input,
  .audio = audio,
};
