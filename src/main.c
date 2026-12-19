#include "config.h"
#include "console.h"
#include "cpu_exec.h"
#include "cpu_interrupts.h"
#include "loader.h"
#include "mem6502.h"
#include "memory_map.h"
#include "mmio.h"
#include "render_ram.h"
#include "video.h"

#define FRAMES_PER_SECOND 60
#define FRAME_NS (1000000000L / FRAMES_PER_SECOND)

static void
print_usage (const char *program)
{
  fprintf (stderr,
           "Usage: %s --bin FILE [options]\n"
           "  -b, --bin FILE    firmware image\n"
           "  -a, --load ADDR   load address in hex (default: E000, or so\n"
           "                    that a larger image ends at FFFF)\n"
           "  -m, --mmio FILE   MMIO map (default: built-in map)\n"
           "  -v, --video       open the video window\n"
           "  -s, --mhz N       CPU speed in MHz (default 1)\n"
           "  -f, --frames N    run N frames without pacing, then stop\n"
           "  -p, --shot FILE   save the last frame as a PPM image\n"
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

static bool
save_screenshot (const char *filename, const Byte *charset, bool tile_mode)
{
  static uint32_t pixels[SCREEN_WIDTH * SCREEN_HEIGHT];
  FILE *file = fopen (filename, "wb");

  if (file == NULL)
    {
      perror ("Failed to save screenshot");
      return false;
    }

  ppu_render (charset, tile_mode, pixels);
  fprintf (file, "P6\n%d %d\n255\n", SCREEN_WIDTH, SCREEN_HEIGHT);

  for (int i = 0; i < SCREEN_WIDTH * SCREEN_HEIGHT; i++)
    {
      Byte rgb[3] = { (Byte)(pixels[i] >> 16), (Byte)(pixels[i] >> 8),
                      (Byte)pixels[i] };
      fwrite (rgb, 1, sizeof rgb, file);
    }

  return fclose (file) == 0;
}

/* Sleep until the next frame is due. */
static void
wait_for_frame (struct timespec *due)
{
  struct timespec now;

  due->tv_nsec += FRAME_NS;
  if (due->tv_nsec >= 1000000000L)
    {
      due->tv_nsec -= 1000000000L;
      due->tv_sec++;
    }

  clock_gettime (CLOCK_MONOTONIC, &now);
  long long wait = (due->tv_sec - now.tv_sec) * 1000000000LL
                   + (due->tv_nsec - now.tv_nsec);

  if (wait > 0)
    {
      struct timespec pause = { wait / 1000000000LL, wait % 1000000000LL };
      nanosleep (&pause, NULL);
    }
  else if (wait < -100000000LL)
    *due = now; /* far behind (window dragged): do not fast-forward */
}

int
main (int argc, char *argv[])
{
  const char *bin_file = NULL;
  const char *mmio_file = NULL;
  const char *shot_file = NULL;
  Word load_addr = ROM_START;
  bool load_addr_given = false;
  double mhz = 1.0;
  long max_frames = 0;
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
        {
          load_addr_given = true;
          i++;
        }
      else if ((strcmp (arg, "--mhz") == 0 || strcmp (arg, "-s") == 0)
               && has_value && (mhz = strtod (argv[i + 1], NULL)) > 0
               && mhz <= 100)
        i++;
      else if ((strcmp (arg, "--frames") == 0 || strcmp (arg, "-f") == 0)
               && has_value && (max_frames = atol (argv[i + 1])) > 0)
        i++;
      else if ((strcmp (arg, "--shot") == 0 || strcmp (arg, "-p") == 0)
               && has_value)
        shot_file = argv[++i];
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

  if (!load_addr_given)
    load_addr = default_load_address (bin_file);

  if (!load_binary_to_memory (&mem, bin_file, load_addr))
    {
      freeMem6502 (&mem);
      return 1;
    }

  /* Keep the firmware's own reset vector; only fill it in when missing. */
  if (mem.Data[RESET_VECTOR] == 0 && mem.Data[RESET_VECTOR + 1] == 0)
    set_reset_vector (&mem, load_addr);

  resetCPU (&cpu, &mem);
  ppu_install_font (&mem.Data[CHARSET_BASE]);
  const Byte *charset = &mem.Data[CHARSET_BASE];

  if (video && !video_init ())
    {
      freeMem6502 (&mem);
      return 1;
    }

  clock_init ();

  const QWord cycles_per_frame = (QWord)(mhz * 1e6 / FRAMES_PER_SECOND);
  QWord frame_end = 0;
  long frames = 0;
  struct timespec due;
  clock_gettime (CLOCK_MONOTONIC, &due);

  bool running = true;
  bool window_open = video;

  while (running && !mmio_exit_requested
         && (max_frames == 0 || frames < max_frames))
    {
      /* Each frame starts with the vertical blank. */
      console.frame++;
      if (console.ctrl & CTRL_VBLANK_NMI)
        cpu_pulse_nmi (&cpu);

      frame_end += cycles_per_frame;

      while (running && !mmio_exit_requested
             && total_cycles_executed < frame_end)
        {
          cpu_handle_pending_interrupt (&bus, &mem, &cpu);

          Word pc = cpu.PC;
          if (!run_cpu_instruction (&bus, &mem, &cpu))
            {
              fprintf (stderr,
                       "CPU halted at $%04X: A=%02X X=%02X Y=%02X SP=%02X "
                       "P=%02X\n",
                       pc, cpu.A, cpu.X, cpu.Y, cpu.SP, cpu.PS);
              running = false;
              status = 1;
            }
        }

      frames++;

      if (window_open
          && !video_update (charset, console.ctrl & CTRL_TILE_MODE))
        {
          window_open = false;
          break;
        }

      if (max_frames == 0)
        wait_for_frame (&due);
    }

  if (shot_file != NULL
      && !save_screenshot (shot_file, charset, console.ctrl & CTRL_TILE_MODE))
    status = 1;

  if (mmio_exit_requested)
    status = mmio_exit_code;

  if (video)
    {
      /* After a CPU fault keep the screen up until the user closes it. */
      while (window_open && !running
             && video_update (charset, console.ctrl & CTRL_TILE_MODE))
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
