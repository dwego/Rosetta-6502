/* Collect runtime statistics through the machine's observer hooks. */
#include "monitor.h"

#include <sys/stat.h>

#define OP_JSR 0x20
#define OP_PHP 0x08
#define OP_PHA 0x48
#define OP_TXS 0x9A
#define OP_BRK 0x00

static void
add_warning (Monitor *monitor, const char *text)
{
  MonitorStats *stats = &monitor->stats;

  snprintf (stats->warnings[stats->warning_count % MONITOR_WARNINGS],
            sizeof stats->warnings[0], "%s", text);
  stats->warning_count++;
}

static void
on_warning (void *context, const char *text)
{
  add_warning (context, text);
}

static void
on_access (void *context, AccessTarget target, unsigned index, Byte data,
           bool write)
{
  MonitorStats *stats = &((Monitor *)context)->stats;

  switch (target)
    {
    case ACCESS_TO_ROM:
      stats->rom_reads += !write;
      break;
    case ACCESS_TO_RAM:
      if (index >= MONITOR_MAX_RAM)
        break;
      stats->value[index] = data;
      if (write)
        {
          stats->writes[index]++;
          stats->ram_writes++;
          stats->write_age[index] = 255;
        }
      else
        {
          stats->reads[index]++;
          stats->ram_reads++;
          stats->read_age[index] = 255;
        }
      break;
    case ACCESS_TO_REGISTER:
      if (!write)
        stats->register_reads++;
      else if (index < MONITOR_MAX_REGISTERS)
        {
          stats->register_writes[index]++;
          stats->register_value[index] = data;
        }
      break;
    default:
      if (write)
        stats->io_writes++;
      else
        stats->io_reads++;
      break;
    }
}

/* Bytes pushed on a stack that shares RAM with the variables. */
static void
check_stack (Monitor *monitor, unsigned sp, unsigned pushed)
{
  MonitorStats *stats = &monitor->stats;
  const MonitorTarget *target = monitor->target;

  stats->stack_depth = 0xFF - (int)sp;
  if (stats->stack_depth > stats->stack_max)
    stats->stack_max = stats->stack_depth;

  for (unsigned i = 1; i <= pushed; i++)
    {
      unsigned address = (sp + i) & 0xFF;
      unsigned cell = address - target->ram_base;
      if (address < target->ram_base || cell >= target->ram_size
          || stats->collided[cell])
        continue;

      const RamSymbol *symbol
          = analysis_symbol (&monitor->analysis, (Word)address);
      if (symbol != NULL)
        {
          char text[200];
          snprintf (text, sizeof text,
                    "stack wrote over variable %s at $%02X", symbol->name,
                    address);
          stats->collided[cell] = true;
          add_warning (monitor, text);
        }
    }
}

static void
on_instruction (void *context, Byte opcode, int line, unsigned cycles,
                unsigned halted)
{
  Monitor *monitor = context;
  MonitorStats *stats = &monitor->stats;
  unsigned sp = monitor->target->cpu ()->SP;
  unsigned ram_end = monitor->target->ram_base + monitor->target->ram_size;

  stats->instructions++;
  stats->cycles += cycles;
  stats->halted_cycles += halted;

  if (line >= 0 && line < MONITOR_MAX_LINES)
    {
      stats->busy[line] = (Word)(stats->busy[line] + cycles);
      if (line >= stats->busy_lines)
        stats->busy_lines = line + 1;
    }

  /* Start-up code often clears RAM with TXS and PHA. Counting begins at the
     first JSR after it, when the stack really holds return addresses. */
  if (opcode == OP_TXS)
    stats->stack_set = true;
  else if (opcode == OP_JSR && stats->stack_set)
    stats->stack_ready = true;

  /* A program may point the stack elsewhere to write video registers with
     PHP, so only a pointer inside RAM counts. */
  if (!stats->stack_ready || sp >= ram_end
      || sp + 1 < monitor->target->ram_base)
    return;

  unsigned pushed = opcode == OP_JSR ? 2
                    : opcode == OP_BRK ? 3
                    : opcode == OP_PHA || opcode == OP_PHP ? 1
                                                            : 0;
  if (pushed > 0)
    check_stack (monitor, sp, pushed);
  else
    stats->stack_depth = 0xFF - (int)sp;
}

static void
on_frame (void *context)
{
  MonitorStats *stats = &((Monitor *)context)->stats;

  stats->frames++;
  memcpy (stats->last_busy, stats->busy, sizeof stats->busy);
  stats->last_lines = stats->busy_lines;
  memset (stats->busy, 0, sizeof stats->busy);
  stats->busy_lines = 0;

  for (int i = 0; i < MONITOR_MAX_RAM; i++)
    {
      stats->read_age[i] = (Byte)(stats->read_age[i] * 3 / 4);
      stats->write_age[i] = (Byte)(stats->write_age[i] * 3 / 4);
    }
}

/* Modification time and size together: rebuilds can happen within a second. */
static long long
stamp (const char *path)
{
  struct stat info;

  if (stat (path, &info) != 0)
    return 0;
  return (long long)info.st_mtime * 1000003LL + (long long)info.st_size;
}

void
monitor_analyse (Monitor *monitor)
{
  size_t size = 0;
  const Byte *rom = monitor->target->rom (&size);
  const Listing *listing = NULL;

  listing_free (&monitor->listing);
  if (monitor->listing_path[0] != '\0')
    {
      monitor->listing_stamp = stamp (monitor->listing_path);
      monitor->listing_failed
          = !listing_load (&monitor->listing, monitor->listing_path);
      if (monitor->listing_failed)
        fprintf (stderr, "monitor: cannot read listing %s\n",
                 monitor->listing_path);
      else
        listing = &monitor->listing;
    }

  analysis_run (&monitor->analysis, rom, size, listing, monitor->target);
}

void
monitor_check_listing (Monitor *monitor)
{
  if (monitor->listing_path[0] == '\0')
    return;

  long long now = stamp (monitor->listing_path);
  if (now != 0 && now != monitor->listing_stamp)
    monitor_analyse (monitor);
}

/* A new image: everything observed so far belongs to the old one. */
static void
on_reset (void *context)
{
  Monitor *monitor = context;

  memset (&monitor->stats, 0, sizeof monitor->stats);
  monitor_analyse (monitor);
}

Monitor *
monitor_create (const MonitorTarget *target, const char *listing_path)
{
  Monitor *monitor = calloc (1, sizeof *monitor);

  if (monitor == NULL)
    return NULL;

  monitor->target = target;
  monitor->rom_bank = -1;
  if (listing_path != NULL)
    snprintf (monitor->listing_path, sizeof monitor->listing_path, "%s",
              listing_path);

  monitor->observer = (Observer){ .context = monitor,
                                  .access = on_access,
                                  .instruction = on_instruction,
                                  .frame = on_frame,
                                  .reset = on_reset,
                                  .warning = on_warning };
  monitor_analyse (monitor);
  target->observe (&monitor->observer);
  return monitor;
}

void
monitor_destroy (Monitor *monitor)
{
  if (monitor == NULL)
    return;

  monitor->target->observe (NULL);
  analysis_free (&monitor->analysis);
  listing_free (&monitor->listing);
  free (monitor);
}
