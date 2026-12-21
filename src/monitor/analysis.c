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

/* Labels such as "reserved_bank" mark space set aside on purpose. */
static bool
starts_reserved (const char *symbol)
{
  static const char word[] = "reserv";

  for (size_t i = 0; word[i] != '\0'; i++)
    if (tolower ((unsigned char)symbol[i]) != word[i])
      return false;
  return true;
}

static bool mentions (const char *text, const char *name);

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
      && last->bank == range->bank
      && last->logical + (last->end - last->start) == range->logical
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

/* Whether an instruction of the same bank names this label. */
static bool
referenced (const Analysis *analysis, const Listing *listing,
            const char *name, DWord bank)
{
  unsigned size = analysis->layout.bank_size;

  for (size_t i = 0; i < listing->count; i++)
    {
      const ListingLine *line = &listing->lines[i];
      if (line->kind == LINE_CODE && line->length > 0
          && line->physical >= analysis->base
          && (line->physical - analysis->base) / size == bank
          && mentions (line->operand, name))
        return true;
    }
  return false;
}

/* Mapper hotspots, cartridge RAM and vectors belong to the hardware. */
static bool
hardware_byte (const CartLayout *layout, DWord offset)
{
  unsigned bank = offset / layout->bank_size;
  unsigned within = offset % layout->bank_size;
  bool last = bank + 1 == layout->banks;

  /* Cartridge RAM: a write port and, above it, a read port. */
  if (within < 2 * layout->ram_size)
    return true;

  /* Offsets in the 4 KiB window, for banks smaller than it too. */
  unsigned window = 4096 - layout->bank_size;
  unsigned at = layout->bank_size < 4096 ? within + window : within;

  if (layout->hotspot_count != 0 && (layout->hotspots_every_bank || last)
      && at >= layout->hotspot_first
      && at < layout->hotspot_first + layout->hotspot_count)
    return true;

  /* The vectors: in every 4 KiB bank, else where the last one is fixed. */
  return (layout->bank_size >= 4096 || last)
         && within + 6 >= layout->bank_size;
}

/* The label on the line, or alone on the one before it. */
static const char *
own_label (const Listing *listing, size_t index)
{
  const ListingLine *line = &listing->lines[index];

  if (line->label[0] != '\0')
    return line->label;
  if (index == 0)
    return NULL;

  const ListingLine *before = &listing->lines[index - 1];
  return before->label[0] != '\0' && before->op[0] == '\0' ? before->label
                                                           : NULL;
}

/* What the listing emits, byte by byte, with its ranges. */
static void
map_listing (Analysis *analysis, const Byte *rom, const Listing *listing)
{
  char symbol[32] = "";
  unsigned size = analysis->layout.bank_size;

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

      if (line->physical < analysis->base
          || line->physical - analysis->base >= analysis->capacity)
        {
          analysis->outside += line->length;
          continue;
        }

      DWord start = line->physical - analysis->base;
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
      bool reserved = line->reserved || starts_reserved (symbol);
      /* A ds the program reads by name is data, whatever it holds. Only its
         own label counts: the fill that follows a table is still fill. */
      const char *name = own_label (listing, i);
      if (line->kind == LINE_FILL && strcmp (line->op, "align") != 0
          && name != NULL && strchr (line->operand, '*') == NULL
          && referenced (analysis, listing, name, start / size))
        use = ROM_DATA;

      /* One range per bank and kind. */
      for (DWord at = start; at < end;)
        {
          RomUse kind = reserved || hardware_byte (&analysis->layout, at)
                            ? ROM_RESERVED
                            : use;
          DWord next = at + 1;
          while (next < end && next % size != 0
                 && (reserved || hardware_byte (&analysis->layout, next)
                         ? ROM_RESERVED
                         : use)
                        == kind)
            next++;

          RomRange range = { .start = at, .end = next, .use = kind,
                             .bank = at / size,
                             .logical = line->logical + (at - start) };
          /* Without rorg the listing may only know offsets. */
          if (range.logical < 0x1000)
            range.logical = 0xF000u + (at % size) % 4096;
          snprintf (range.file, sizeof range.file, "%s", line->file);
          snprintf (range.symbol, sizeof range.symbol, "%s", symbol);
          add_range (analysis, &analysis->range_capacity, &range);
          memset (analysis->map + at, kind, next - at);
          at = next;
        }

      /* The rest of a line of unknown length could be anything. */
      if (!line->length_known)
        for (DWord at = end; at < analysis->capacity && at / size == start / size
                             && analysis->map[at] == ROM_FREE;
             at++)
          analysis->map[at] = ROM_UNKNOWN;
    }
}

/*
   Bytes that no line emitted. They are free when the listing accounts for the
   image: then the assembler filled them, all with one value. A gap with mixed
   values holds something the listing does not show.
*/
static void
classify_gaps (Analysis *analysis, const Byte *rom)
{
  bool trusted = analysis->has_listing && analysis->mismatches == 0
                 && analysis->outside == 0 && !analysis->partial_listing;
  unsigned size = analysis->layout.bank_size;

  for (size_t at = 0; at < analysis->capacity;)
    {
      if (analysis->map[at] != ROM_FREE && analysis->map[at] != ROM_UNKNOWN)
        {
          at++;
          continue;
        }
      if (hardware_byte (&analysis->layout, (DWord)at))
        {
          analysis->map[at++] = ROM_RESERVED;
          continue;
        }

      size_t end = at;
      bool uniform = true, doubtful = false;
      while (end < analysis->capacity && (end == at || end % size != 0)
             && (analysis->map[end] == ROM_FREE
                 || analysis->map[end] == ROM_UNKNOWN)
             && !hardware_byte (&analysis->layout, (DWord)end))
        {
          uniform &= rom[end] == rom[at];
          doubtful |= analysis->map[end] == ROM_UNKNOWN;
          end++;
        }
      memset (analysis->map + at,
              trusted && uniform && !doubtful ? ROM_FREE : ROM_UNKNOWN,
              end - at);
      at = end;
    }
}

static void
count_banks (Analysis *analysis, const Byte *rom)
{
  unsigned size = analysis->layout.bank_size;

  for (size_t at = 0; at < analysis->capacity; at++)
    {
      analysis->used[analysis->map[at]]++;
      if (at / size < analysis->layout.banks)
        analysis->banks[at / size].used[analysis->map[at]]++;
    }

  /* Where each bank is seen: from its first range, else from its vectors. */
  for (unsigned bank = 0; bank < analysis->layout.banks; bank++)
    {
      Word base = 0;
      for (size_t i = 0; i < analysis->range_count && base == 0; i++)
        if (analysis->ranges[i].bank == bank)
          base = (Word)(analysis->ranges[i].logical
                        - (analysis->ranges[i].start - bank * size));

      if (base == 0)
        {
          size_t end = (size_t)(bank + 1) * size;
          Byte high = end >= 4 && end <= analysis->capacity ? rom[end - 3] : 0;
          base = (Word)(((high & 0x10) ? high & 0xF0 : 0xF0) << 8);
          if (size < 4096)
            base = (Word)(base + (bank + 1 == analysis->layout.banks
                                      ? 4096 - size
                                      : 0));
        }
      analysis->banks[bank].base = base;
    }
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

  target->layout (&analysis->layout);
  /* An image the cartridge does not describe counts as one bank. */
  if (analysis->layout.bank_size == 0
      || (size_t)analysis->layout.bank_size * analysis->layout.banks != size)
    analysis->layout = (CartLayout){ .mapper = "none",
                                     .bank_size = (unsigned)size,
                                     .banks = 1 };
  if (size == 0)
    return;

  analysis->map = calloc (size, 1);
  analysis->banks = calloc (analysis->layout.banks, sizeof analysis->banks[0]);
  if (analysis->map == NULL || analysis->banks == NULL)
    {
      analysis_free (analysis);
      return;
    }

  if (listing != NULL && listing->count > 0)
    {
      analysis->has_listing = true;
      analysis->partial_listing = listing->partial;
      analysis->base = rom_base (listing);
      map_listing (analysis, rom, listing);
      map_ram (analysis, listing, target);
      count_references (analysis, listing, target);
    }

  classify_gaps (analysis, rom);
  count_banks (analysis, rom);
}

void
analysis_free (Analysis *analysis)
{
  free (analysis->map);
  free (analysis->banks);
  free (analysis->ranges);
  memset (analysis, 0, sizeof *analysis);
}
