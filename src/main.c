#include "atari2600.h"
#include "config.h"
#include "cpu_exec.h"
#include "machine.h"
#include "memory_map.h"
#include "mmio.h"
#include "monitor_window.h"
#include "render_ram.h"
#include "rosetta.h"
#include "video.h"

static void
print_usage (const char *program)
{
  fprintf (stderr,
           "Usage: %s --bin FILE [options]\n"
           "  -b, --bin FILE    firmware or cartridge image\n"
           "  -M, --machine M   rosetta (default) or 2600 (default for .a26)\n"
           "  -a, --load ADDR   load address in hex (default: E000, or so\n"
           "                    that a larger image ends at FFFF)\n"
           "  -m, --mmio FILE   MMIO map (default: built-in map)\n"
           "  -v, --video       open the video window\n"
           "  -s, --mhz N       CPU speed in MHz (default 1)\n"
           "  -f, --frames N    run N frames without pacing, then stop\n"
           "  -p, --shot FILE   save the last frame as a PPM image\n"
           "  -r, --ram         open the RAM viewer on exit\n"
           "Atari 2600:\n"
           "  --mapper NAME     2k 4k f8 f6 f4 f8sc f6sc f4sc fa e0 3f\n"
           "  --pal             PAL timing and colours\n"
           "  --full-frame      show every scanline\n"
           "  --paddle          mouse as paddle 0\n"
           "  --no-phosphor     do not blend consecutive frames\n"
           "  --clean-ram       zeroed RAM instead of power-on garbage\n"
           "  --seed N          repeat the same garbage\n"
           "  --no-warnings     hide compatibility warnings\n"
           "  --watch           reload when the file changes\n"
           "  --trace N         print the first N instructions\n"
           "  --break ADDR      pause when PC reaches this address\n"
           "  --monitor         memory analysis window (needs --video)\n"
           "  --listing FILE    DASM listing for the monitor's static analysis\n"
           "  window keys: P pause, F frame, G line, B step, T state, R reload\n",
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
save_screenshot (const char *filename, const Machine *machine)
{
  static uint32_t pixels[MAX_FRAME_WIDTH * MAX_FRAME_HEIGHT];
  FILE *file = fopen (filename, "wb");

  if (file == NULL)
    {
      perror ("Failed to save screenshot");
      return false;
    }

  machine->render (pixels);
  fprintf (file, "P6\n%d %d\n255\n", machine->width, machine->height);

  for (int i = 0; i < machine->width * machine->height; i++)
    {
      Byte rgb[3] = { (Byte)(pixels[i] >> 16), (Byte)(pixels[i] >> 8),
                      (Byte)pixels[i] };
      fwrite (rgb, 1, sizeof rgb, file);
    }

  return fclose (file) == 0;
}

/* Sleep until the next frame is due. */
static void
wait_for_frame (struct timespec *due, const Machine *machine)
{
  struct timespec now;
  double seconds = machine->frame_seconds != NULL ? machine->frame_seconds ()
                                                  : 1.0 / 60;

  due->tv_nsec += (long)(seconds * 1e9);
  if (due->tv_nsec >= 1000000000L)
    {
      due->tv_nsec -= 1000000000L;
      due->tv_sec++;
    }

  clock_gettime (CLOCK_MONOTONIC, &now);
  long long wait = (due->tv_sec - now.tv_sec) * 1000000000LL
                   + (due->tv_nsec - now.tv_nsec);

  if (wait < -100000000LL)
    *due = now; /* far behind (window dragged): do not fast-forward */

  /* The system may wake us milliseconds late, which shows as stutter: sleep
     short of the deadline, then spin up to it. */
  const long long spin = 4000000;
  if (wait > spin)
    {
      struct timespec pause
          = { (wait - spin) / 1000000000LL, (wait - spin) % 1000000000LL };
      nanosleep (&pause, NULL);
    }

  while (wait > 0)
    {
      clock_gettime (CLOCK_MONOTONIC, &now);
      wait = (due->tv_sec - now.tv_sec) * 1000000000LL
             + (due->tv_nsec - now.tv_nsec);
    }
}

int
main (int argc, char *argv[])
{
  RosettaOptions options = { .load_addr = ROM_START, .mhz = 1.0 };
  Atari2600Options atari = { .random_memory = true,
                             .seed = (uint32_t)time (NULL),
                             .warnings = true,
                             .phosphor = true,
                             .break_address = -1 };
  const char *machine_name = NULL;
  const char *shot_file = NULL;
  long max_frames = 0;
  bool ram_view = false;
  bool video = false;
  bool use_monitor = false;
  const char *listing_file = NULL;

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
        options.bin_file = argv[++i];
      else if ((strcmp (arg, "--machine") == 0 || strcmp (arg, "-M") == 0)
               && has_value)
        machine_name = argv[++i];
      else if ((strcmp (arg, "--mmio") == 0 || strcmp (arg, "-m") == 0)
               && has_value)
        options.mmio_file = argv[++i];
      else if ((strcmp (arg, "--load") == 0 || strcmp (arg, "-a") == 0)
               && has_value
               && parse_address (argv[i + 1], &options.load_addr))
        {
          options.load_addr_given = true;
          i++;
        }
      else if ((strcmp (arg, "--mhz") == 0 || strcmp (arg, "-s") == 0)
               && has_value
               && (options.mhz = strtod (argv[i + 1], NULL)) > 0
               && options.mhz <= 100)
        i++;
      else if ((strcmp (arg, "--frames") == 0 || strcmp (arg, "-f") == 0)
               && has_value && (max_frames = atol (argv[i + 1])) > 0)
        i++;
      else if ((strcmp (arg, "--shot") == 0 || strcmp (arg, "-p") == 0)
               && has_value)
        shot_file = argv[++i];
      else if (strcmp (arg, "--monitor") == 0)
        use_monitor = true;
      else if (strcmp (arg, "--listing") == 0 && has_value)
        listing_file = argv[++i];
      else if (strcmp (arg, "--pal") == 0)
        atari.pal = true;
      else if (strcmp (arg, "--full-frame") == 0)
        atari.full_frame = true;
      else if (strcmp (arg, "--no-phosphor") == 0)
        atari.phosphor = false;
      else if (strcmp (arg, "--paddle") == 0)
        atari.paddle = true;
      else if (strcmp (arg, "--clean-ram") == 0)
        atari.random_memory = false;
      else if (strcmp (arg, "--no-warnings") == 0)
        atari.warnings = false;
      else if (strcmp (arg, "--watch") == 0)
        atari.watch = true;
      else if (strcmp (arg, "--mapper") == 0 && has_value)
        atari.mapper = argv[++i];
      else if (strcmp (arg, "--seed") == 0 && has_value)
        atari.seed = (uint32_t)strtoul (argv[++i], NULL, 10);
      else if (strcmp (arg, "--trace") == 0 && has_value)
        atari.trace = atol (argv[++i]);
      else if (strcmp (arg, "--break") == 0 && has_value)
        {
          Word address;
          if (!parse_address (argv[++i], &address))
            {
              print_usage (argv[0]);
              return 1;
            }
          atari.break_address = address;
        }
      else
        {
          print_usage (argv[0]);
          return 1;
        }
    }

  if (options.bin_file == NULL)
    {
      print_usage (argv[0]);
      return 1;
    }

  if (machine_name == NULL)
    {
      const char *dot = strrchr (options.bin_file, '.');
      machine_name = dot && strcmp (dot, ".a26") == 0 ? "2600" : "rosetta";
    }

  if (listing_file != NULL && !use_monitor)
    {
      fprintf (stderr, "--listing is only used by --monitor\n");
      return 1;
    }
  if (use_monitor && (!video || strcmp (machine_name, "2600") != 0))
    {
      fprintf (stderr, "--monitor needs --video and the 2600 machine\n");
      return 1;
    }

  const Machine *machine = NULL;
  debug_set_level (DEBUG_OFF);

  if (strcmp (machine_name, "2600") == 0)
    {
      atari2600_configure (&atari);
      if (atari.random_memory)
        printf ("RAM seed: %u\n", atari.seed);
      if (!atari2600_load (options.bin_file))
        return 1;
      machine = &atari2600_machine;
    }
  else if (strcmp (machine_name, "rosetta") == 0)
    {
      if (!rosetta_start (&options))
        return 1;
      machine = &rosetta_machine;
    }
  else
    {
      print_usage (argv[0]);
      return 1;
    }

  if (video && !video_init (machine))
    return 1;

  Monitor *monitor = NULL;
  if (use_monitor)
    {
      monitor = monitor_create (&monitor_atari2600, listing_file);
      if (monitor == NULL || !monitor_window_open (monitor, machine))
        {
          monitor_destroy (monitor);
          video_shutdown ();
          return 1;
        }
    }

  int status = 0;
  bool running = true;
  bool window_open = video;
  long frames = 0;
  struct timespec due;
  clock_gettime (CLOCK_MONOTONIC, &due);

  while (running && !mmio_exit_requested
         && (max_frames == 0 || frames < max_frames))
    {
      running = machine->run_frame ();
      if (!running)
        status = 1;
      frames++;

      if (window_open && !video_update (machine))
        {
          window_open = false;
          break;
        }

      if (max_frames == 0)
        wait_for_frame (&due, machine);
    }

  if (shot_file != NULL && !save_screenshot (shot_file, machine))
    status = 1;

  if (mmio_exit_requested)
    status = mmio_exit_code;

  if (video)
    {
      /* After a CPU fault keep the screen up until the user closes it. */
      while (window_open && !running && video_update (machine))
        wait_for_frame (&due, machine);

      monitor_window_close ();
      video_shutdown ();
    }
  monitor_destroy (monitor);

  if (machine == &rosetta_machine)
    {
      if (ram_view)
        render_ram_matrix (rosetta_memory ());
      rosetta_stop ();
    }

  return status;
}
