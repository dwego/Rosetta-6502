#include "config.h"
#include "cpu_exec.h"
#include "cpu_interrupts.h"
#include "loader.h"
#include "mem6502.h"
#include "memory_map.h"
#include "mmio.h"
#include "render_ram.h"
#include "video.h"

/* About one 60 Hz frame at CPU_FREQ_HZ. */
#define CYCLES_PER_SLICE (CPU_FREQ_HZ / 60)

static void
print_usage (const char *program)
{
  fprintf (stderr,
           "Usage: %s --bin FILE [options]\n"
           "  -b, --bin FILE    firmware image\n"
           "  -a, --load ADDR   load address in hex (default E000)\n"
           "  -m, --mmio FILE   MMIO map (default: built-in map)\n"
           "  -v, --video       open the video window\n"
           "  -r, --ram         open the RAM viewer on exit\n",
           program);
}

static bool
parse_address (const char *text, Word *address)
{
  if (*text == '$')
    text++;

  char *end = NULL;
  unsigned long value = strtoul (text, &end, 16);

  if (end == text || *end != '\0' || value > 0xFFFF)
    return false;

  *address = (Word)value;
  return true;
}

int
main (int argc, char *argv[])
{
  const char *bin_file = NULL;
  const char *mmio_file = NULL;
  Word load_addr = ROM_START;
  bool ram_view = false;
  bool video = false;

  for (int i = 1; i < argc; i++)
    {
      const char *arg = argv[i];
      bool has_value = i + 1 < argc;

      if (strcmp (arg, "--ram") == 0 || strcmp (arg, "-r") == 0)
        ram_view = true;
      else if (strcmp (arg, "--video") == 0 || strcmp (arg, "-v") == 0)
        video = true;
      else if ((strcmp (arg, "--bin") == 0 || strcmp (arg, "-b") == 0)
               && has_value)
        bin_file = argv[++i];
      else if ((strcmp (arg, "--mmio") == 0 || strcmp (arg, "-m") == 0)
               && has_value)
        mmio_file = argv[++i];
      else if ((strcmp (arg, "--load") == 0 || strcmp (arg, "-a") == 0)
               && has_value && parse_address (argv[i + 1], &load_addr))
        i++;
      else
        {
          print_usage (argv[0]);
          return 1;
        }
    }

  if (bin_file == NULL)
    {
      print_usage (argv[0]);
      return 1;
    }

  debug_set_level (DEBUG_OFF);

  if (mmio_file == NULL)
    mmio_load_defaults ();
  else if (!mmio_load_config (mmio_file))
    return 1;

  CPU6502 cpu;
  MEM6502 mem;
  Bus6502 bus = { 0 };
  int status = 0;

  initializeMem6502 (&mem);

  if (!load_binary_to_memory (&mem, bin_file, load_addr))
    {
      freeMem6502 (&mem);
      return 1;
    }

  /* Keep the firmware's own reset vector; only fill it in when missing. */
  if (mem.Data[RESET_VECTOR] == 0 && mem.Data[RESET_VECTOR + 1] == 0)
    set_reset_vector (&mem, load_addr);

  resetCPU (&cpu, &mem);

  if (video && !video_init ())
    {
      freeMem6502 (&mem);
      return 1;
    }

  clock_init ();

  bool running = true;
  bool window_open = video;

  while (running && !mmio_exit_requested)
    {
      QWord slice_end = total_cycles_executed + CYCLES_PER_SLICE;

      while (running && !mmio_exit_requested
             && total_cycles_executed < slice_end)
        {
          cpu_handle_pending_interrupt (&bus, &mem, &cpu);

          if (!run_cpu_instruction (&bus, &mem, &cpu))
            {
              running = false;
              status = 1;
            }
        }

      if (window_open && !video_update ())
        {
          window_open = false;
          break;
        }

      sync_clock ();
    }

  if (video)
    {
      /* After a CPU fault keep the screen up until the user closes it. */
      while (window_open && status != 0 && video_update ())
        {
          struct timespec frame = { 0, 16000000 };
          nanosleep (&frame, NULL);
        }

      video_shutdown ();
    }

  if (ram_view)
    render_ram_matrix (mem);

  freeMem6502 (&mem);
  return status;
}
