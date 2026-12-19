#include "atari2600.h"
#include "config.h"
#include "cpu_exec.h"
#include "machine.h"
#include "memory_map.h"
#include "mmio.h"
#include "render_ram.h"
#include "rosetta.h"
#include "video.h"

#define FRAME_NS (1000000000L / 60)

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
  RosettaOptions options = { .load_addr = ROM_START, .mhz = 1.0 };
  const char *machine_name = NULL;
  const char *shot_file = NULL;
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

  const Machine *machine = NULL;
  debug_set_level (DEBUG_OFF);

  if (strcmp (machine_name, "2600") == 0)
    {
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
        wait_for_frame (&due);
    }

  if (shot_file != NULL && !save_screenshot (shot_file, machine))
    status = 1;

  if (mmio_exit_requested)
    status = mmio_exit_code;

  if (video)
    {
      /* After a CPU fault keep the screen up until the user closes it. */
      while (window_open && !running && video_update (machine))
        wait_for_frame (&due);

      video_shutdown ();
    }

  if (machine == &rosetta_machine)
    {
      if (ram_view)
        render_ram_matrix (rosetta_memory ());
      rosetta_stop ();
    }

  return status;
}
