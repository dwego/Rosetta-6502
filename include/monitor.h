#ifndef MONITOR_H
#define MONITOR_H

#include "config.h"
#include "cpu6502.h"
#include "listing.h"
#include "observer.h"

/*
   Memory analysis monitor.

   Two kinds of information, never mixed:
   - static: read from the ROM image and the DASM listing (Analysis);
   - runtime: observed while the machine runs (MonitorStats).

   A machine is described by a MonitorTarget, so the rest of the monitor does
   not depend on the Atari 2600.
*/

#define MONITOR_MAX_RAM 2048
#define MONITOR_MAX_REGISTERS 64
#define MONITOR_MAX_SYMBOLS 256
#define MONITOR_MAX_OVERLAPS 32
#define MONITOR_MAX_LINES 320
#define MONITOR_WARNINGS 8

typedef struct
{
  QWord frame;
  int line, column, lines, bank;
  bool paused, halted;
  int cycles_per_line;
  Byte timer, port_a, port_b, ddr_a, ddr_b;
  unsigned timer_interval;
  bool timer_underflow;
} MonitorStatus;

typedef struct
{
  const char *name;
  Word ram_base;
  unsigned ram_size;
  unsigned register_count;

  const char *(*register_name) (unsigned reg);
  /* Which device an address written in the program selects. */
  AccessTarget (*decode) (Word address, unsigned *index);
  const Byte *(*rom) (size_t *size);
  const CPU6502 *(*cpu) (void);
  Byte (*peek) (Word address);
  void (*status) (MonitorStatus *status);
  void (*observe) (const Observer *observer);
} MonitorTarget;

extern const MonitorTarget monitor_atari2600;

/* ---- Static analysis ---- */

typedef enum
{
  ROM_FREE, /* nothing in the listing put a byte here */
  ROM_CODE,
  ROM_DATA,
  ROM_PADDING
} RomUse;

typedef struct
{
  DWord start, end; /* ROM offsets, end not included */
  RomUse use;
  char file[64];
  char symbol[32];
} RomRange;

typedef struct
{
  char name[32];
  char file[64];
  Word address;
  unsigned size;
  bool equate; /* "name = address" rather than a reservation */
} RamSymbol;

typedef struct
{
  size_t capacity;
  bool has_listing;
  size_t used[4]; /* bytes per RomUse; only with a listing */
  Byte *map;      /* RomUse of every ROM byte */
  RomRange *ranges;
  size_t range_count;

  RamSymbol symbols[MONITOR_MAX_SYMBOLS];
  size_t symbol_count;
  int overlaps[MONITOR_MAX_OVERLAPS][2]; /* indexes into symbols */
  size_t overlap_count;
  unsigned ram_declared; /* distinct RAM bytes with a symbol */

  unsigned register_refs[MONITOR_MAX_REGISTERS]; /* instructions */

  Word nmi, reset, irq; /* from the end of the image */

  /* Signs that the listing does not describe this ROM. */
  size_t mismatches, outside, unknown_lengths;
} Analysis;

/* listing may be NULL. analysis must be zeroed or freed. */
void analysis_run (Analysis *analysis, const Byte *rom, size_t size,
                   const Listing *listing, const MonitorTarget *target);
void analysis_free (Analysis *analysis);
/* The symbol covering a RAM offset, or NULL. */
const RamSymbol *analysis_symbol (const Analysis *analysis, Word address);

/* ---- Runtime statistics ---- */

typedef struct
{
  QWord reads[MONITOR_MAX_RAM], writes[MONITOR_MAX_RAM];
  Byte value[MONITOR_MAX_RAM];          /* last value seen on the bus */
  Byte read_age[MONITOR_MAX_RAM];       /* 255 just now, fades to 0 */
  Byte write_age[MONITOR_MAX_RAM];
  QWord rom_reads, ram_reads, ram_writes;
  QWord register_reads, io_reads, io_writes;

  QWord register_writes[MONITOR_MAX_REGISTERS];
  Byte register_value[MONITOR_MAX_REGISTERS];

  QWord instructions, cycles, halted_cycles, frames;

  bool stack_set;    /* the program has run TXS */
  bool stack_ready;  /* ...and then its first JSR: start-up is over */
  int stack_depth, stack_max;
  bool collided[MONITOR_MAX_RAM];

  /* CPU cycles spent running, per scanline. */
  Word busy[MONITOR_MAX_LINES], last_busy[MONITOR_MAX_LINES];
  int busy_lines, last_lines;

  char warnings[MONITOR_WARNINGS][200]; /* ring of the latest */
  QWord warning_count;
} MonitorStats;

/* ---- The monitor ---- */

typedef struct
{
  const MonitorTarget *target;
  char listing_path[1024]; /* empty: no listing */
  long long listing_stamp;
  bool listing_failed;
  Listing listing;
  Analysis analysis;
  MonitorStats stats;
  Observer observer;
} Monitor;

/* Start observing. The machine must already have an image loaded. */
Monitor *monitor_create (const MonitorTarget *target,
                         const char *listing_path);
void monitor_destroy (Monitor *monitor);
/* Read the image and listing again. */
void monitor_analyse (Monitor *monitor);
/* Analyse again when the listing file has changed. */
void monitor_check_listing (Monitor *monitor);

/* ---- Drawing ---- */

#define MONITOR_WIDTH 564
#define MONITOR_HEIGHT 384

typedef enum
{
  TAB_OVERVIEW,
  TAB_CPU,
  TAB_RAM,
  TAB_ROM,
  TAB_TIA,
  TAB_RIOT,
  TAB_TIMING,
  TAB_COUNT
} MonitorTab;

/* Draw into MONITOR_WIDTH x MONITOR_HEIGHT ARGB pixels. Returns how far the
   tab's list can be scrolled. */
int monitor_draw (const Monitor *monitor, MonitorTab tab, int scroll,
                  uint32_t *pixels);
/* The tab under a pixel, or -1. */
int monitor_tab_at (int x, int y);

#endif /* MONITOR_H */
