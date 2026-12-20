/*
   Static analysis: what the ROM image and its DASM listing say, before any
   instruction runs. Zero bytes are never assumed to be free: only the listing
   tells which bytes were emitted.
*/
#include "monitor.h"

#include "opcodes.h"

#include <ctype.h>

/* ---- ROM ---- */

static bool
emits (const ListingLine *line)
{
  return !line->uninitialised && line->length > 0
         && (line->kind == LINE_CODE || line->kind == LINE_DATA
             || line->kind == LINE_FILL);
}

static RomUse
use_of (LineKind kind)
{
  return kind == LINE_CODE ? ROM_CODE
         : kind == LINE_DATA ? ROM_DATA
                             : ROM_PADDING;
}

/* The address that corresponds to the first byte of the image. */
static DWord
rom_base (const Listing *listing)
{
  DWord base = 0xFFFFFFFFu;

  for (size_t i = 0; i < listing->count; i++)
    if (emits (&listing->lines[i]) && listing->lines[i].physical < base)
      base = listing->lines[i].physical;
  return base == 0xFFFFFFFFu ? 0 : base;
}

static bool
add_range (Analysis *analysis, size_t *capacity, const RomRange *range)
{
  RomRange *last = analysis->range_count > 0
                       ? &analysis->ranges[analysis->range_count - 1]
                       : NULL;

  if (last != NULL && last->end == range->start && last->use == range->use
      && strcmp (last->symbol, range->symbol) == 0
      && strcmp (last->file, range->file) == 0)
    {
      last->end = range->end;
      return true;
    }

  if (analysis->range_count == *capacity)
    {
      size_t bigger = *capacity ? *capacity * 2 : 64;
      RomRange *ranges
          = realloc (analysis->ranges, bigger * sizeof ranges[0]);
      if (ranges == NULL)
        return false;
      analysis->ranges = ranges;
      *capacity = bigger;
    }

  analysis->ranges[analysis->range_count++] = *range;
  return true;
}

static void
map_rom (Analysis *analysis, const Byte *rom, const Listing *listing)
{
  DWord base = rom_base (listing);
  size_t capacity = 0;
  char symbol[32] = "";

  for (size_t i = 0; i < listing->count; i++)
    {
      const ListingLine *line = &listing->lines[i];

      /* An origin starts something new: the labels before it do not apply. */
      if (line->kind == LINE_ORG || line->kind == LINE_RORG)
        symbol[0] = '\0';

      /* Local labels (.loop) belong to the previous global one. */
      if (line->label[0] != '\0' && line->label[0] != '.' && !line->uninitialised
          && line->kind != LINE_EQUATE)
        snprintf (symbol, sizeof symbol, "%s", line->label);

      if (!emits (line))
        continue;
      if (!line->length_known)
        analysis->unknown_lengths++;

      if (line->physical < base
          || line->physical - base >= analysis->capacity)
        {
          analysis->outside += line->length;
          continue;
        }

      DWord start = line->physical - base;
      DWord end = start + line->length;
      if (end > analysis->capacity)
        {
          analysis->outside += end - analysis->capacity;
          end = (DWord)analysis->capacity;
        }

      if (line->kind != LINE_FILL)
        for (int b = 0; b < line->shown && start + (DWord)b < end; b++)
          if (rom[start + (DWord)b] != line->bytes[b])
            analysis->mismatches++;

      RomUse use = use_of (line->kind);
      for (DWord at = start; at < end; at++)
        analysis->map[at] = (Byte)use;

      RomRange range = { .start = start, .end = end, .use = use };
      snprintf (range.file, sizeof range.file, "%s", line->file);
      snprintf (range.symbol, sizeof range.symbol, "%s", symbol);
      add_range (analysis, &capacity, &range);
    }

  for (size_t at = 0; at < analysis->capacity; at++)
    analysis->used[analysis->map[at]]++;
}

/* ---- RAM ---- */

/* Whether text mentions name as a whole identifier. */
static bool
mentions (const char *text, const char *name)
{
  size_t length = strlen (name);

  for (const char *at = strstr (text, name); at != NULL;
       at = strstr (at + 1, name))
    {
      bool starts = at == text
                    || !(isalnum ((unsigned char)at[-1]) || at[-1] == '_'
                         || at[-1] == '.');
      bool ends = !(isalnum ((unsigned char)at[length]) || at[length] == '_');
      if (starts && ends)
        return true;
    }
  return false;
}

/* An equate is a variable only if some instruction uses it as an address:
   "color = $C8" loaded with "#color" is just a constant. */
static bool
used_as_address (const Listing *listing, const char *name)
{
  for (size_t i = 0; i < listing->count; i++)
    {
      const ListingLine *line = &listing->lines[i];
      if (line->kind == LINE_CODE && line->operand[0] != '#'
          && mentions (line->operand, name))
        return true;
    }
  return false;
}

static void
add_symbol (Analysis *analysis, const ListingLine *line, unsigned address,
            unsigned size, bool equate)
{
  /* A redefinition of the same name is not a second variable. */
  for (size_t i = 0; i < analysis->symbol_count; i++)
    if (strcmp (analysis->symbols[i].name, line->label) == 0
        && analysis->symbols[i].address == address)
      return;

  if (analysis->symbol_count == MONITOR_MAX_SYMBOLS)
    return;

  RamSymbol *symbol = &analysis->symbols[analysis->symbol_count++];
  snprintf (symbol->name, sizeof symbol->name, "%s", line->label);
  snprintf (symbol->file, sizeof symbol->file, "%s", line->file);
  symbol->address = (Word)address;
  symbol->size = size;
  symbol->equate = equate;
}

static int
by_address (const void *left, const void *right)
{
  const RamSymbol *a = left, *b = right;
  return a->address != b->address ? (int)a->address - (int)b->address
                                  : strcmp (a->name, b->name);
}

static void
map_ram (Analysis *analysis, const Listing *listing,
         const MonitorTarget *target)
{
  unsigned first = target->ram_base, last = first + target->ram_size;

  for (size_t i = 0; i < listing->count; i++)
    {
      const ListingLine *line = &listing->lines[i];

      if (line->label[0] == '\0')
        continue;

      if (line->kind == LINE_EQUATE && line->shown >= 2)
        {
          /* The listing prints the value of an equate, high byte first. */
          unsigned value = (unsigned)line->bytes[0] << 8 | line->bytes[1];
          if (value >= first && value < last
              && used_as_address (listing, line->label))
            add_symbol (analysis, line, value, 1, true);
        }
      else if (line->uninitialised && line->address >= first
               && line->address < last)
        {
          unsigned size = line->length;

          /* A label alone on its line names what the next ones reserve. */
          for (size_t next = i + 1; size == 0 && next < listing->count; next++)
            {
              if (listing->lines[next].label[0] != '\0'
                  || listing->lines[next].kind == LINE_ORG)
                break;
              size = listing->lines[next].length;
            }
          if (size > 0)
            add_symbol (analysis, line, line->address,
                        size > last - line->address ? last - line->address
                                                    : size,
                        false);
        }
    }

  qsort (analysis->symbols, analysis->symbol_count,
         sizeof analysis->symbols[0], by_address);

  bool covered[MONITOR_MAX_RAM] = { false };
  for (size_t i = 0; i < analysis->symbol_count; i++)
    {
      const RamSymbol *a = &analysis->symbols[i];

      for (unsigned b = 0; b < a->size; b++)
        covered[a->address - first + b] = true;

      for (size_t j = i + 1; j < analysis->symbol_count; j++)
        if (analysis->symbols[j].address < a->address + a->size
            && analysis->overlap_count < MONITOR_MAX_OVERLAPS)
          {
            analysis->overlaps[analysis->overlap_count][0] = (int)i;
            analysis->overlaps[analysis->overlap_count][1] = (int)j;
            analysis->overlap_count++;
          }
    }

  for (unsigned i = 0; i < target->ram_size; i++)
    analysis->ram_declared += covered[i];
}

const RamSymbol *
analysis_symbol (const Analysis *analysis, Word address)
{
  for (size_t i = 0; i < analysis->symbol_count; i++)
    {
      const RamSymbol *symbol = &analysis->symbols[i];
      if (address >= symbol->address
          && address < symbol->address + symbol->size)
        return symbol;
    }
  return NULL;
}

/* ---- Video register references ---- */

/* Count instructions whose operand names a video register. Indexed accesses
   are counted on their base address. */
static void
count_references (Analysis *analysis, const Listing *listing,
                  const MonitorTarget *target)
{
  for (size_t i = 0; i < listing->count; i++)
    {
      const ListingLine *line = &listing->lines[i];
      if (line->kind != LINE_CODE || line->shown < 2)
        continue;

      Word address;
      switch (opcode_table[line->bytes[0]].mode)
        {
        case AM_ZP: case AM_ZPX: case AM_ZPY:
          address = line->bytes[1];
          break;
        case AM_ABS: case AM_ABSX: case AM_ABSY:
          if (line->shown < 3 || line->bytes[0] == 0x20
              || line->bytes[0] == 0x4C)
            continue; /* JSR and JMP go there, they do not access it */
          address = (Word)(line->bytes[1] | line->bytes[2] << 8);
          break;
        default:
          continue;
        }

      unsigned index;
      if (target->decode (address, &index) == ACCESS_TO_REGISTER
          && index < MONITOR_MAX_REGISTERS)
        analysis->register_refs[index]++;
    }
}

/* ---- Entry points ---- */

static Word
vector (const Byte *rom, size_t size, size_t from_end)
{
  return (Word)(rom[size - from_end] | rom[size - from_end + 1] << 8);
}

void
analysis_run (Analysis *analysis, const Byte *rom, size_t size,
              const Listing *listing, const MonitorTarget *target)
{
  analysis_free (analysis);
  analysis->capacity = size;

  if (size >= 6)
    {
      analysis->nmi = vector (rom, size, 6);
      analysis->reset = vector (rom, size, 4);
      analysis->irq = vector (rom, size, 2);
    }

  if (listing == NULL || listing->count == 0 || size == 0)
    return;

  analysis->map = calloc (size, 1);
  if (analysis->map == NULL)
    return;

  analysis->has_listing = true;
  map_rom (analysis, rom, listing);
  map_ram (analysis, listing, target);
  count_references (analysis, listing, target);
}

void
analysis_free (Analysis *analysis)
{
  free (analysis->map);
  free (analysis->ranges);
  memset (analysis, 0, sizeof *analysis);
}
