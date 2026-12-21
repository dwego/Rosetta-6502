/*
   The monitor's screen, drawn into a plain pixel buffer so it needs no window
   and can be tested. Green titles mark runtime observations, amber titles
   mark static analysis.
*/
#include "monitor.h"

#include "../video/font5x7.h"
#include "opcodes.h"

#include <stdarg.h>

#define CELL_W 6
#define CELL_H 10
#define TAB_W 80
#define TOP 30
#define FOOTER (MONITOR_HEIGHT - 11)

#define BACK 0xFF14161Au
#define PANEL 0xFF1E2127u
#define LINE 0xFF30343Cu
#define TEXT 0xFFD4D7DDu
#define DIM 0xFF737A86u
#define RUNTIME 0xFF7FD88Fu
#define STATIC 0xFFE5B567u
#define ACCENT 0xFFBD9DFFu
#define BAD 0xFFFF6B6Bu
#define READ 0xFF4FA8E8u
#define WRITE 0xFFF0736Au

static const uint32_t use_color[ROM_USE_COUNT]
    = { 0xFF2A2E36u, 0xFF6C8CFFu, 0xFF5FD3B0u,
        0xFF8A6D3Bu, 0xFFB06AB3u, 0xFF5A606Cu };
static const char *const use_names[ROM_USE_COUNT]
    = { "free", "code", "data", "padding", "reserved", "unknown" };

/* The ROM tab's bank list. */
#define BANK_TOP 68
#define BANK_ROW 11
#define BANK_ROWS 8
static const char *const tab_names[TAB_COUNT]
    = { "Overview", "CPU", "RAM", "ROM", "TIA", "RIOT", "Timing" };

/* ---- Primitives ---- */

static void
fill (uint32_t *pixels, int x, int y, int width, int height, uint32_t color)
{
  for (int row = y < 0 ? 0 : y; row < y + height && row < MONITOR_HEIGHT;
       row++)
    for (int column = x < 0 ? 0 : x;
         column < x + width && column < MONITOR_WIDTH; column++)
      pixels[row * MONITOR_WIDTH + column] = color;
}

static void
text (uint32_t *pixels, int x, int y, uint32_t color, const char *format, ...)
{
  char buffer[128];
  va_list arguments;
  va_start (arguments, format);
  vsnprintf (buffer, sizeof buffer, format, arguments);
  va_end (arguments);

  for (const char *c = buffer; *c != '\0'; c++, x += CELL_W)
    {
      if (*c < 0x20 || *c > 0x7E)
        continue;
      for (int column = 0; column < 5; column++)
        for (int row = 0; row < 7; row++)
          if (font5x7[*c - 0x20][column] >> row & 1)
            fill (pixels, x + column, y + row, 1, 1, color);
    }
}

static void
title (uint32_t *pixels, int x, int y, uint32_t color, const char *name)
{
  fill (pixels, x, y + 1, 2, 7, color);
  text (pixels, x + 6, y, color, "%s", name);
}

static void
bar (uint32_t *pixels, int x, int y, int width, double part, uint32_t color)
{
  part = part < 0 ? 0 : part > 1 ? 1 : part;
  fill (pixels, x, y, width, 8, PANEL);
  fill (pixels, x, y, (int)(width * part + 0.5), 8, color);
}

/* Black through blue and orange to white. */
static uint32_t
heat (double level)
{
  static const int stops[4][3]
      = { { 30, 33, 39 }, { 50, 80, 170 }, { 235, 130, 50 },
          { 255, 245, 200 } };

  level = level < 0 ? 0 : level > 1 ? 1 : level;
  int step = level >= 1 ? 2 : (int)(level * 3);
  double mix = level * 3 - step;
  int rgb[3];
  for (int i = 0; i < 3; i++)
    rgb[i] = (int)(stops[step][i]
                   + (stops[step + 1][i] - stops[step][i]) * mix);
  return 0xFF000000u | (uint32_t)(rgb[0] << 16 | rgb[1] << 8 | rgb[2]);
}

static int
bits (QWord value)
{
  int count = 0;
  for (; value != 0; value >>= 1)
    count++;
  return count;
}

/* Rows of a scrolled list that fit between y and the footer. */
static int
visible_rows (int y)
{
  return (FOOTER - 4 - y) / CELL_H;
}

static int
scroll_limit (size_t count, int y)
{
  int extra = (int)count - visible_rows (y);
  return extra > 0 ? extra : 0;
}

/* ---- Shared pieces ---- */

/* Bytes the program really occupies: not padding, not set aside. */
static size_t
effective (const size_t *used)
{
  return used[ROM_CODE] + used[ROM_DATA];
}

/* A bar divided by use: code, data, reserved, padding, unknown, then free. */
static void
use_bar (uint32_t *pixels, int x, int y, int width, const size_t *used,
         size_t total)
{
  static const RomUse order[]
      = { ROM_CODE, ROM_DATA, ROM_RESERVED, ROM_PADDING, ROM_UNKNOWN };
  size_t before = 0;

  fill (pixels, x, y, width, 8, use_color[ROM_FREE]);
  for (size_t i = 0; total > 0 && i < sizeof order / sizeof order[0]; i++)
    {
      int from = (int)(before * (size_t)width / total);
      before += used[order[i]];
      int to = (int)(before * (size_t)width / total);
      /* Something present is never invisible. */
      if (used[order[i]] > 0 && to == from && from < width)
        to = from + 1;
      fill (pixels, x + from, y, to - from, 8, use_color[order[i]]);
    }
}

static int
touched_cells (const Monitor *monitor)
{
  int count = 0;
  for (unsigned i = 0; i < monitor->target->ram_size; i++)
    count += monitor->stats.reads[i] + monitor->stats.writes[i] > 0;
  return count;
}

static void
listing_problems (const Monitor *monitor, uint32_t *pixels, int x, int y)
{
  const Analysis *a = &monitor->analysis;

  if (monitor->listing_failed)
    text (pixels, x, y, BAD, "Cannot read the listing file.");
  else if (!a->has_listing)
    text (pixels, x, y, DIM,
          "No listing: run dasm -l and pass --listing FILE.");
  else if (a->mismatches > 0 || a->outside > 0)
    text (pixels, x, y, BAD,
          "Listing does not match ROM: %zu bytes differ, %zu outside.",
          a->mismatches, a->outside);
  else if (a->unknown_lengths > 0)
    text (pixels, x, y, STATIC,
          "%zu lines of unknown length: occupancy is a lower bound.",
          a->unknown_lengths);
}

static void
warnings (const MonitorStats *stats, uint32_t *pixels, int y, int rows)
{
  title (pixels, 8, y, RUNTIME, "SUSPICIOUS ACCESSES");
  text (pixels, 140, y, DIM, "%llu in total",
        (unsigned long long)stats->warning_count);

  if (stats->warning_count == 0)
    text (pixels, 14, y + CELL_H + 2, DIM, "none observed");

  for (int i = 0; i < rows && (QWord)i < stats->warning_count; i++)
    text (pixels, 14, y + 2 + CELL_H * (i + 1), BAD, "%.90s",
          stats->warnings[(stats->warning_count - 1 - (QWord)i)
                          % MONITOR_WARNINGS]);
}

/* ---- Tabs ---- */

static void
draw_overview (const Monitor *monitor, const MonitorStatus *status,
               uint32_t *pixels)
{
  const Analysis *a = &monitor->analysis;
  const MonitorStats *s = &monitor->stats;
  unsigned ram = monitor->target->ram_size;
  int y = TOP;

  title (pixels, 8, y, STATIC, "ROM");
  if (a->map != NULL)
    {
      double part = (double)effective (a->used) / (double)a->capacity;
      use_bar (pixels, 100, y, 240, a->used, a->capacity);
      if (a->has_listing)
        text (pixels, 348, y, TEXT, "%.1f%% used", part * 100);
      else
        text (pixels, 348, y, DIM, "occupancy unknown");
      text (pixels, 100, y + 11, TEXT,
            "mapper %s, %zu bytes, %u bank%s of %u", a->layout.mapper,
            a->capacity, a->layout.banks, a->layout.banks == 1 ? "" : "s",
            a->layout.bank_size);
      text (pixels, 100, y + 21, DIM,
            "used %zu (code %zu, data %zu)  reserved %zu",
            effective (a->used), a->used[ROM_CODE], a->used[ROM_DATA],
            a->used[ROM_RESERVED]);
      text (pixels, 100, y + 31, DIM, "free %zu  padding %zu  unknown %zu",
            a->used[ROM_FREE], a->used[ROM_PADDING], a->used[ROM_UNKNOWN]);
    }
  listing_problems (monitor, pixels, 100, y + 42);
  y += 56;

  title (pixels, 8, y, STATIC, "RAM symbols");
  bar (pixels, 100, y, 240, (double)a->ram_declared / ram, STATIC);
  text (pixels, 348, y, TEXT, "%u/%u bytes, %zu overlaps", a->ram_declared,
        ram, a->overlap_count);
  y += 14;
  title (pixels, 8, y, RUNTIME, "RAM touched");
  bar (pixels, 100, y, 240, (double)touched_cells (monitor) / ram, RUNTIME);
  text (pixels, 348, y, TEXT, "%d/%u bytes", touched_cells (monitor), ram);
  y += 14;
  title (pixels, 8, y, RUNTIME, "Stack");
  bar (pixels, 100, y, 240, (double)s->stack_max / ram, ACCENT);
  if (s->stack_ready)
    text (pixels, 348, y, TEXT, "%d now, %d max", s->stack_depth,
          s->stack_max);
  else
    text (pixels, 348, y, DIM, "waiting for the first JSR");
  y += 22;

  int peak = 0, peak_line = 0;
  for (int i = 0; i < s->last_lines; i++)
    if (s->last_busy[i] > peak)
      peak = s->last_busy[i], peak_line = i;

  title (pixels, 8, y, RUNTIME, "EXECUTION");
  y += 12;
  text (pixels, 14, y, TEXT, "frame %llu   %d lines   line %d, clock %d",
        (unsigned long long)status->frame, status->lines, status->line,
        status->column);
  text (pixels, 14, y + CELL_H, TEXT, "cycles %llu   instructions %llu",
        (unsigned long long)total_cycles_executed,
        (unsigned long long)s->instructions);
  text (pixels, 14, y + 2 * CELL_H, TEXT,
        "busiest scanline: %d of %d cycles (line %d)", peak,
        status->cycles_per_line, peak_line);
  text (pixels, 14, y + 3 * CELL_H, TEXT, "RAM reads %llu   writes %llu",
        (unsigned long long)s->ram_reads, (unsigned long long)s->ram_writes);
  y += 4 * CELL_H + 10;

  warnings (s, pixels, y, MONITOR_WARNINGS);
}

static void
draw_cpu (const Monitor *monitor, uint32_t *pixels)
{
  const CPU6502 *cpu = monitor->target->cpu ();
  const MonitorStats *s = &monitor->stats;
  static const char flags[] = "NV-BDIZC";
  int y = TOP;

  title (pixels, 8, y, RUNTIME, "REGISTERS");
  y += 14;
  text (pixels, 14, y, TEXT, "PC %04X   A %02X   X %02X   Y %02X   SP %02X",
        cpu->PC, cpu->A, cpu->X, cpu->Y, cpu->SP);
  y += 14;
  for (int i = 0; i < 8; i++)
    {
      bool set = cpu->PS >> (7 - i) & 1;
      fill (pixels, 14 + i * 16, y, 13, 11, set ? ACCENT : PANEL);
      text (pixels, 18 + i * 16, y + 2, set ? BACK : DIM, "%c", flags[i]);
    }
  text (pixels, 150, y + 2, DIM, "P = %02X", cpu->PS);
  y += 22;

  title (pixels, 8, y, RUNTIME, "NEXT INSTRUCTIONS");
  title (pixels, 300, y, RUNTIME, "STACK (top first)");
  Word pc = cpu->PC;
  for (int i = 0; i < 16; i++)
    {
      Byte bytes[3];
      char line[32];
      for (int b = 0; b < 3; b++)
        bytes[b] = monitor->target->peek ((Word)(pc + b));
      disassemble (pc, bytes, line, sizeof line);
      text (pixels, 14, y + 14 + i * CELL_H, i == 0 ? ACCENT : TEXT,
            "%04X  %s", pc, line);
      pc = (Word)(pc + opcode_length (bytes[0]));
    }

  unsigned depth = s->stack_ready ? (unsigned)s->stack_depth : 0;
  for (unsigned i = 0; i < depth && i < 16; i++)
    {
      unsigned address = (cpu->SP + 1u + i) & 0xFF;
      text (pixels, 306, y + 14 + (int)i * CELL_H, TEXT, "$%02X: %02X", address,
            monitor->target->peek ((Word)address));
    }
  if (depth == 0)
    text (pixels, 306, y + 14, DIM, s->stack_ready ? "empty" : "waiting for first JSR");
  y += 14 + 16 * CELL_H + 8;

  text (pixels, 14, y, TEXT, "total cycles %llu   halted by WSYNC %llu",
        (unsigned long long)total_cycles_executed,
        (unsigned long long)s->halted_cycles);
  text (pixels, 14, y + CELL_H, TEXT, "stack depth %d, deepest %d bytes",
        s->stack_depth, s->stack_max);
}

static int
draw_ram (const Monitor *monitor, int scroll, uint32_t *pixels)
{
  const Analysis *a = &monitor->analysis;
  const MonitorStats *s = &monitor->stats;
  const MonitorTarget *target = monitor->target;
  int rows = (int)(target->ram_size / 16);
  int y = TOP;

  /* Larger memories than the grid holds are out of view for now. */
  rows = rows > 8 ? 8 : rows;

  title (pixels, 8, y, RUNTIME, "CONTENTS");
  text (pixels, 80, y, READ, "read");
  text (pixels, 116, y, WRITE, "written");
  title (pixels, 346, y, RUNTIME, "ACCESS HEATMAP (log)");
  y += 12;

  QWord most = 1;
  for (unsigned i = 0; i < target->ram_size; i++)
    if (s->reads[i] + s->writes[i] > most)
      most = s->reads[i] + s->writes[i];

  for (int column = 0; column < 16; column++)
    text (pixels, 36 + column * 18, y, DIM, "%X", column);
  y += CELL_H;

  for (int row = 0; row < rows; row++)
    {
      int top = y + row * 12;
      text (pixels, 8, top, DIM, "%02X:", target->ram_base + row * 16);
      for (int column = 0; column < 16; column++)
        {
          int cell = row * 16 + column;
          Word address = (Word)(target->ram_base + cell);
          int x = 33 + column * 18;

          if (s->write_age[cell] > 40)
            fill (pixels, x, top - 2, 16, 11, 0xFF6A2F2Cu);
          else if (s->read_age[cell] > 40)
            fill (pixels, x, top - 2, 16, 11, 0xFF1F4866u);
          text (pixels, x + 3, top,
                s->reads[cell] + s->writes[cell] > 0 ? TEXT : DIM, "%02X",
                target->peek (address));
          if (analysis_symbol (a, address) != NULL)
            fill (pixels, x + 2, top + 8, 12, 1, STATIC);

          fill (pixels, 346 + column * 13, top - 2, 12, 11,
                heat ((double)bits (s->reads[cell] + s->writes[cell])
                      / bits (most)));
        }
    }
  y += rows * 12 + 6;

  text (pixels, 8, y, TEXT, "reads %llu   writes %llu",
        (unsigned long long)s->ram_reads, (unsigned long long)s->ram_writes);
  text (pixels, 346, y, DIM, "underline = has a symbol");
  y += 14;

  title (pixels, 8, y, STATIC, "SYMBOLS");
  text (pixels, 80, y, DIM, "name, address, size  |  runtime reads, writes");
  y += 12;

  if (a->symbol_count == 0)
    text (pixels, 14, y, DIM,
          a->has_listing ? "none declared" : "needs --listing");

  /* Overlaps first: they are the likely bugs. */
  size_t total = a->overlap_count + a->symbol_count;
  int limit = scroll_limit (total, y);
  scroll = scroll > limit ? limit : scroll;

  for (int row = 0; row < visible_rows (y); row++)
    {
      size_t index = (size_t)(row + scroll);
      if (index >= total)
        break;

      if (index < a->overlap_count)
        {
          const RamSymbol *first = &a->symbols[a->overlaps[index][0]];
          const RamSymbol *second = &a->symbols[a->overlaps[index][1]];
          text (pixels, 14, y + row * CELL_H, BAD,
                "possible overlap at $%02X: %s and %s", second->address,
                first->name, second->name);
          continue;
        }

      const RamSymbol *symbol = &a->symbols[index - a->overlap_count];
      QWord reads = 0, writes = 0;
      for (unsigned i = 0; i < symbol->size; i++)
        {
          unsigned cell = symbol->address - target->ram_base + i;
          reads += s->reads[cell];
          writes += s->writes[cell];
        }
      text (pixels, 14, y + row * CELL_H, TEXT,
            "%-20.20s $%02X %3u %-3s  %10llu %10llu  %.24s", symbol->name,
            symbol->address, symbol->size, symbol->equate ? "equ" : "ds",
            (unsigned long long)reads, (unsigned long long)writes,
            symbol->file);
    }
  return limit;
}

unsigned
monitor_rom_bank (const Monitor *monitor)
{
  unsigned banks = monitor->analysis.layout.banks;

  if (monitor->rom_bank >= 0 && (unsigned)monitor->rom_bank < banks)
    return (unsigned)monitor->rom_bank;

  MonitorStatus status;
  monitor->target->status (&status);
  return status.bank >= 0 && (unsigned)status.bank < banks
             ? (unsigned)status.bank
             : 0;
}

/* The first bank of the list: the selected one is always among them. */
static unsigned
first_bank_row (const Monitor *monitor)
{
  unsigned selected = monitor_rom_bank (monitor);
  return selected < BANK_ROWS ? 0 : selected - BANK_ROWS + 1;
}

int
monitor_bank_at (const Monitor *monitor, int x, int y)
{
  if (x < 0 || x >= MONITOR_WIDTH || y < BANK_TOP
      || y >= BANK_TOP + BANK_ROWS * BANK_ROW)
    return -1;

  unsigned bank
      = first_bank_row (monitor) + (unsigned)(y - BANK_TOP) / BANK_ROW;
  return bank < monitor->analysis.layout.banks ? (int)bank : -1;
}

static void
draw_banks (const Monitor *monitor, uint32_t *pixels)
{
  const Analysis *a = &monitor->analysis;
  unsigned size = a->layout.bank_size;
  unsigned selected = monitor_rom_bank (monitor);
  unsigned first = first_bank_row (monitor);

  for (unsigned row = 0; row < BANK_ROWS && first + row < a->layout.banks;
       row++)
    {
      unsigned bank = first + row;
      const RomBank *b = &a->banks[bank];
      int y = BANK_TOP + (int)row * BANK_ROW;
      bool active = monitor->target->bank_mapped (bank);

      if (bank == selected)
        fill (pixels, 8, y - 2, 548, BANK_ROW, PANEL);
      if (active)
        fill (pixels, 8, y - 1, 3, 9, RUNTIME);
      text (pixels, 14, y, active ? RUNTIME : bank == selected ? TEXT : DIM,
            "%c%2u %05X-%05X $%04X-%04X", bank == selected ? '>' : ' ', bank,
            (unsigned)(bank * size), (unsigned)((bank + 1) * size - 1),
            b->base, (Word)(b->base + size - 1));
      use_bar (pixels, 214, y, 240, b->used, size);
      if (a->has_listing)
        text (pixels, 460, y, TEXT, "%5.1f%%",
              100.0 * (double)effective (b->used) / (double)size);
      if (active)
        text (pixels, 508, y, RUNTIME, "active");
    }
}

/* The ranges of one bank, or its source lines. Returns the scroll limit. */
static int
draw_bank_list (const Monitor *monitor, unsigned bank, int y, int scroll,
                uint32_t *pixels)
{
  const Analysis *a = &monitor->analysis;
  const Listing *listing = &monitor->listing;
  unsigned size = a->layout.bank_size;
  size_t count = 0;

  /* First pass counts for the scroll limit, second draws. */
  for (int pass = 0; pass < 2; pass++)
    {
      size_t index = 0;
      const char *label = ""; /* alone on an earlier line */
      size_t items = monitor->rom_source ? listing->count : a->range_count;

      if (pass == 1)
        {
          int limit = scroll_limit (count, y);
          scroll = scroll > limit ? limit : scroll;
        }

      for (size_t i = 0; i < items; i++)
        {
          const ListingLine *line = NULL;
          const RomRange *range = NULL;

          if (monitor->rom_source)
            {
              line = &listing->lines[i];
              if (line->kind == LINE_ORG || line->kind == LINE_RORG)
                label = "";
              if (line->label[0] != '\0' && line->length == 0)
                label = line->label;
              if (line->uninitialised || line->length == 0
                  || line->kind == LINE_EQUATE || line->physical < a->base
                  || line->physical - a->base >= a->capacity
                  || (line->physical - a->base) / size != bank)
                continue;
            }
          else
            {
              range = &a->ranges[i];
              if (range->bank != bank)
                continue;
            }

          const char *name = "";
          if (line != NULL)
            {
              name = line->label[0] != '\0' ? line->label : label;
              label = "";
            }

          size_t at = index++;
          if (pass == 0 || at < (size_t)scroll
              || at - (size_t)scroll >= (size_t)visible_rows (y))
            continue;
          int top = y + (int)(at - (size_t)scroll) * CELL_H;

          if (line != NULL)
            {
              DWord offset = line->physical - a->base;
              DWord logical = line->logical >= 0x1000
                                  ? line->logical
                                  : a->banks[bank].base + offset % size;
              fill (pixels, 14, top, 4, 7, use_color[a->map[offset]]);
              text (pixels, 22, top, TEXT, "%05X $%04X %-14.14s %-6.6s %.40s",
                    offset, (Word)logical, name, line->op,
                    line->operand);
            }
          else
            {
              fill (pixels, 14, top, 4, 7, use_color[range->use]);
              text (pixels, 22, top, TEXT,
                    "%05X $%04X %5u  %-8s %-22.22s %.20s", range->start,
                    (Word)range->logical, range->end - range->start,
                    use_names[range->use],
                    range->symbol[0] != '\0' ? range->symbol : "(no label)",
                    range->file);
            }
        }
      count = index;
    }
  return scroll_limit (count, y);
}

static int
draw_rom (const Monitor *monitor, int scroll, uint32_t *pixels)
{
  const Analysis *a = &monitor->analysis;
  int y = TOP;

  title (pixels, 8, y, STATIC, "ROM");
  if (a->map == NULL)
    return 0;
  text (pixels, 44, y, TEXT, "%s  %zu bytes  %u bank%s of %u",
        a->layout.mapper, a->capacity, a->layout.banks,
        a->layout.banks == 1 ? "" : "s", a->layout.bank_size);
  y += 12;
  listing_problems (monitor, pixels, 14, y);
  y += 12;

  for (int use = 0; use < ROM_USE_COUNT; use++)
    {
      int x = 14 + use * 92;
      fill (pixels, x, y, 8, 8, use_color[use]);
      text (pixels, x + 12, y, TEXT, "%s", use_names[use]);
    }

  draw_banks (monitor, pixels);

  unsigned bank = monitor_rom_bank (monitor);
  const RomBank *b = &a->banks[bank];
  size_t end = (size_t)(bank + 1) * a->layout.bank_size;
  unsigned shown = a->layout.banks < BANK_ROWS ? a->layout.banks : BANK_ROWS;
  y = BANK_TOP + (int)shown * BANK_ROW + 4;

  title (pixels, 8, y, STATIC, "BANK");
  text (pixels, 44, y, TEXT,
        "%u: code %zu data %zu reserved %zu padding %zu free %zu unknown %zu",
        bank, b->used[ROM_CODE], b->used[ROM_DATA], b->used[ROM_RESERVED],
        b->used[ROM_PADDING], b->used[ROM_FREE], b->used[ROM_UNKNOWN]);
  y += 11;

  const Byte *rom = NULL;
  size_t rom_size = 0;
  rom = monitor->target->rom (&rom_size);
  if (a->layout.bank_size >= 4096 && end <= rom_size)
    text (pixels, 14, y, DIM, "NMI $%04X  RESET $%04X  IRQ $%04X",
          rom[end - 6] | rom[end - 5] << 8, rom[end - 4] | rom[end - 3] << 8,
          rom[end - 2] | rom[end - 1] << 8);
  y += 11;

  /* The bank's allocation map: each column is one or more bytes. */
  const int columns = 512;
  size_t start = (size_t)bank * a->layout.bank_size;
  size_t per_cell = (a->layout.bank_size + columns - 1) / columns;
  for (size_t cell = 0; cell * per_cell < a->layout.bank_size; cell++)
    {
      /* Show the most used kind present, so small items stay visible. */
      Byte use = ROM_FREE;
      for (size_t i = 0;
           i < per_cell && cell * per_cell + i < a->layout.bank_size; i++)
        if (a->map[start + cell * per_cell + i] != ROM_FREE)
          use = a->map[start + cell * per_cell + i];
      fill (pixels, 14 + (int)cell, y, 1, 6, use_color[use]);
    }
  y += 10;

  if (!a->has_listing)
    return 0;

  title (pixels, 8, y, STATIC, monitor->rom_source ? "SOURCE" : "RANGES");
  text (pixels, 68, y, DIM,
        monitor->rom_source
            ? "offset, address, label, operation   [ ] bank  A active  V ranges"
            : "offset, address, size, kind, symbol [ ] bank  A active  V source");
  y += 12;

  return draw_bank_list (monitor, bank, y, scroll, pixels);
}

static void
draw_tia (const Monitor *monitor, uint32_t *pixels)
{
  const MonitorTarget *target = monitor->target;
  const MonitorStats *s = &monitor->stats;
  const Analysis *a = &monitor->analysis;
  unsigned rows = (target->register_count + 1) / 2;
  int y = TOP;

  title (pixels, 8, y, RUNTIME, "VIDEO REGISTERS: last value, writes");
  title (pixels, 300, y, STATIC, "refs = instructions in listing");
  y += 14;

  for (int half = 0; half < 2; half++)
    text (pixels, 14 + half * 276, y, DIM, "reg    val     writes  refs");
  y += 12;

  for (unsigned reg = 0; reg < target->register_count; reg++)
    {
      int x = 14 + (int)(reg / rows) * 276;
      int top = y + (int)(reg % rows) * CELL_H;
      bool written = s->register_writes[reg] > 0;
      char value[8] = "--", refs[8] = "--";

      if (written)
        snprintf (value, sizeof value, "%02X", s->register_value[reg]);
      if (a->has_listing)
        snprintf (refs, sizeof refs, "%u", a->register_refs[reg]);

      text (pixels, x, top, written ? TEXT : DIM, "%-6s %-3s %10llu %5s",
            target->register_name (reg), value,
            (unsigned long long)s->register_writes[reg], refs);
    }

  text (pixels, 14, FOOTER - 14, DIM,
        "register reads (collisions, inputs): %llu",
        (unsigned long long)s->register_reads);
}

static void
draw_riot (const Monitor *monitor, const MonitorStatus *status,
           uint32_t *pixels)
{
  const MonitorStats *s = &monitor->stats;
  int y = TOP;

  title (pixels, 8, y, RUNTIME, "TIMER");
  y += 14;
  text (pixels, 14, y, TEXT, "INTIM %02X (%3u)   interval %u cycles   %s",
        status->timer, status->timer, status->timer_interval,
        status->timer_underflow ? "EXPIRED" : "counting");
  bar (pixels, 14, y + 14, 256, status->timer / 255.0,
       status->timer_underflow ? BAD : RUNTIME);
  y += 34;

  title (pixels, 8, y, RUNTIME, "PORTS");
  y += 14;
  text (pixels, 14, y, TEXT, "SWCHA %02X  SWACNT %02X   joysticks",
        status->port_a, status->ddr_a);
  text (pixels, 14, y + CELL_H, TEXT, "SWCHB %02X  SWBCNT %02X   switches",
        status->port_b, status->ddr_b);
  y += 2 * CELL_H + 12;

  title (pixels, 8, y, RUNTIME, "ACCESSES");
  y += 14;
  text (pixels, 14, y, TEXT, "I/O and timer reads %llu   writes %llu",
        (unsigned long long)s->io_reads, (unsigned long long)s->io_writes);
  text (pixels, 14, y + CELL_H, TEXT, "RAM reads %llu   writes %llu",
        (unsigned long long)s->ram_reads, (unsigned long long)s->ram_writes);
  text (pixels, 14, y + 2 * CELL_H, TEXT, "ROM reads %llu",
        (unsigned long long)s->rom_reads);
}

static void
draw_timing (const Monitor *monitor, const MonitorStatus *status,
             uint32_t *pixels)
{
  const MonitorStats *s = &monitor->stats;
  int y = TOP;

  title (pixels, 8, y, RUNTIME, "FRAME");
  y += 14;
  text (pixels, 14, y, TEXT, "frame %llu   bank %d",
        (unsigned long long)status->frame, status->bank);
  text (pixels, 14, y + CELL_H, TEXT,
        "beam: line %d, clock %d   last frame: %d lines", status->line,
        status->column, status->lines);
  y += 2 * CELL_H + 10;

  title (pixels, 8, y, RUNTIME, "CPU CYCLES PER SCANLINE (last frame)");
  y += 14;

  const int height = 190;
  fill (pixels, 30, y, 512, height, PANEL);
  int limit = status->cycles_per_line;
  for (int mark = 0; mark <= limit; mark += 19)
    {
      int at = y + height - mark * height / limit;
      text (pixels, 8, at - 3, DIM, "%2d", mark);
      fill (pixels, 30, at, 512, 1, LINE);
    }

  int lines = s->last_lines;
  int width = lines > 0 && lines <= 256 ? 2 : 1;
  int busiest = 0, total = 0;
  for (int i = 0; i < lines && i * width < 512; i++)
    {
      int used = s->last_busy[i];
      int tall = (used > limit ? limit : used) * height / limit;
      fill (pixels, 30 + i * width, y + height - tall, width, tall,
            used > limit - 4 ? BAD : used > limit / 2 ? STATIC : RUNTIME);
      total += used;
      busiest = used > busiest ? used : busiest;
    }
  y += height + 6;

  text (pixels, 30, y, DIM, "scanline 0 .. %d", lines > 0 ? lines - 1 : 0);
  text (pixels, 14, y + 14, TEXT,
        "busiest line %d/%d cycles, frame total %d; the rest is WSYNC wait",
        busiest, limit, total);
  text (pixels, 14, y + 14 + CELL_H, DIM,
        "an instruction counts on the line where it started");
}

/* ---- Screen ---- */

int
monitor_tab_at (int x, int y)
{
  if (y < 0 || y >= 18 || x < 2 || x >= 2 + TAB_COUNT * TAB_W)
    return -1;
  return (x - 2) / TAB_W;
}

int
monitor_draw (const Monitor *monitor, MonitorTab tab, int scroll,
              uint32_t *pixels)
{
  MonitorStatus status;
  monitor->target->status (&status);

  fill (pixels, 0, 0, MONITOR_WIDTH, MONITOR_HEIGHT, BACK);
  fill (pixels, 0, 0, MONITOR_WIDTH, 19, PANEL);
  for (int i = 0; i < TAB_COUNT; i++)
    {
      int x = 2 + i * TAB_W;
      if (i == (int)tab)
        {
          fill (pixels, x, 0, TAB_W - 2, 19, BACK);
          fill (pixels, x, 0, TAB_W - 2, 2, ACCENT);
        }
      text (pixels, x + 6, 7, i == (int)tab ? TEXT : DIM, "%d %s", i + 1,
            tab_names[i]);
    }

  int limit = 0;
  scroll = scroll < 0 ? 0 : scroll;
  switch (tab)
    {
    case TAB_OVERVIEW: draw_overview (monitor, &status, pixels); break;
    case TAB_CPU: draw_cpu (monitor, pixels); break;
    case TAB_RAM: limit = draw_ram (monitor, scroll, pixels); break;
    case TAB_ROM: limit = draw_rom (monitor, scroll, pixels); break;
    case TAB_TIA: draw_tia (monitor, pixels); break;
    case TAB_RIOT: draw_riot (monitor, &status, pixels); break;
    default: draw_timing (monitor, &status, pixels); break;
    }

  fill (pixels, 0, FOOTER - 3, MONITOR_WIDTH, 14, PANEL);
  const char *state = status.halted ? "HALTED"
                      : status.paused ? "PAUSED"
                                      : "RUNNING";
  text (pixels, 8, FOOTER,
        status.halted ? BAD : status.paused ? STATIC : RUNTIME, "%s", state);
  text (pixels, 68, FOOTER, DIM,
        "P pause  B step  G line  F frame  R reload  Tab/1-7  arrows scroll");
  return limit;
}
