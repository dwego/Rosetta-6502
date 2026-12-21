#include "test_monitor.h"

#include "atari2600.h"
#include "cart.h"
#include "machine.h"
#include "monitor.h"
#include "riot.h"
#include "tia.h"
#include "unity.h"

#include <stdarg.h>

#define ROM_BYTES 4096
#define LISTING_PATH "build/monitor_test.lst"

/* A program that uses two variables and the stack, one frame per loop. */
static const Byte program[] = {
  0x78,             /* F000 SEI */
  0xA2, 0xFF,       /* F001 LDX #$FF */
  0x9A,             /* F003 TXS */
  0xA9, 0x02,       /* F004 frame: LDA #2 */
  0x85, 0x00,       /* F006 STA VSYNC */
  0x85, 0x02,       /* F008 STA WSYNC */
  0xA9, 0x00,       /* F00A LDA #0 */
  0x85, 0x00,       /* F00C STA VSYNC */
  0x85, 0x80,       /* F00E STA $80 */
  0xA5, 0x80,       /* F010 LDA $80 */
  0x20, 0x1A, 0xF0, /* F012 JSR sub */
  0x4C, 0x04, 0xF0, /* F015 JMP frame */
  0xEA, 0xEA,       /* F018 padding */
  0x48,             /* F01A sub: PHA */
  0x68,             /* F01B PLA */
  0x60,             /* F01C RTS */
};

static const char listing_text[]
    = "------- FILE main.asm LEVEL 1 PASS 1\n"
      "      1  0000 ????\t\t\t\t      processor\t6502\n"
      "      2  0000 ????\t       00 00\t   COLOR      =\t$c8\n"
      "      3  0000 ????\t       00 80\t   alias      =\t$80\n"
      "      4 U0000 ????\t\t\t\t      seg.u\tvars\n"
      "      5 U0080\t\t\t\t\t      org\t$80\n"
      "      6 U0080\t\t       00\t   pos\t      ds\t1\n"
      "      7 U0081\t\t       00 00\t   ptr\t      ds\t2\n"
      "      8 U0083\t\t       00 00 00 00*big\t      ds\t10\n"
      "      9 U008d\n"
      "     10  0000 ????\t\t\t\t      seg\tcode\n"
      "     11  f000\t\t\t\t\t      org\t$f000\n"
      "     12  f000\t\t       78\t   start      sei\n"
      "     13  f001\t\t       a2 ff\t\t      ldx\t#$ff\n"
      "     14  f003\t\t       9a\t\t      txs\n"
      "     15  f004\t\t       a9 02\t   .frame     lda\t#2\n"
      "     16  f006\t\t       85 00\t\t      sta\t$00\n"
      "     17  f008\t\t       85 02\t\t      sta\t$02\n"
      "     18  f00a\t\t       a9 00\t\t      lda\t#0\n"
      "     19  f00c\t\t       85 00\t\t      sta\t$00\n"
      "     20  f00e\t\t       85 80\t\t      sta\talias\t; not COLOR\n"
      "     21  f010\t\t       a5 80\t\t      lda\tpos\n"
      "     22  f012\t\t       20 1a f0\t\t      jsr\tsub\n"
      "     23  f015\t\t       4c 04 f0\t\t      jmp\t.frame\n"
      "------- FILE lib.asm LEVEL 2 PASS 1\n"
      "      0  f018\t\t\t\t      include\t\"lib.asm\"\n"
      "      1  f018\t\t       ea ea\t\t      ds\t2,$ea\n"
      "      2  f01a\t\t       48\t   sub\t      pha\n"
      "      3  f01b\t\t       68\t\t      pla\n"
      "      4  f01c\t\t       60\t\t      rts\n"
      "------- FILE main.asm\n"
      "     25  f01d\t\t\t\t\t      if\t0\n"
      "     26  f01d\t\t\t\t  -\t      .byte\t9\n"
      "     27  f01d\t\t\t\t\t      endif\n"
      "     28  fffc\t\t\t\t\t      org\t$fffc\n"
      "     29  fffc\t\t       00 f0\t\t      .word.w\tstart\n"
      "     30  fffe\t\t       00 f0\t\t      .word.w\tstart\n"
      "--- Symbol List (sorted by symbol)\n"
      "start                    f000              (R )\n";

static void
build_rom (Byte *rom)
{
  memset (rom, 0, ROM_BYTES);
  memcpy (rom, program, sizeof program);
  rom[0xFFD] = 0xF0;
  rom[0xFFF] = 0xF0;
}

static void
power_on (void)
{
  static Byte rom[ROM_BYTES];
  Atari2600Options options
      = { .break_address = -1, .random_memory = true, .seed = 1234 };

  build_rom (rom);
  atari2600_configure (&options);
  TEST_ASSERT_TRUE (atari2600_insert (rom, sizeof rom));
}

static void
write_listing (const char *extra)
{
  FILE *file = fopen (LISTING_PATH, "wb");
  TEST_ASSERT_NOT_NULL (file);
  fputs (listing_text, file);
  fputs (extra, file);
  fclose (file);
}

static const ListingLine *
find (const Listing *listing, DWord address, LineKind kind)
{
  for (size_t i = 0; i < listing->count; i++)
    if (listing->lines[i].address == address
        && listing->lines[i].kind == kind)
      return &listing->lines[i];
  return NULL;
}

static void
test_listing_parsing (void)
{
  Listing listing = { 0 };
  TEST_ASSERT_TRUE (listing_parse (&listing, listing_text, NULL));

  const ListingLine *line = find (&listing, 0xF000, LINE_CODE);
  TEST_ASSERT_NOT_NULL (line);
  TEST_ASSERT_EQUAL_STRING ("start", line->label);
  TEST_ASSERT_EQUAL_STRING ("sei", line->op);
  TEST_ASSERT_EQUAL_STRING ("main.asm", line->file);

  line = find (&listing, 0xF01A, LINE_CODE);
  TEST_ASSERT_NOT_NULL (line);
  TEST_ASSERT_EQUAL_STRING ("lib.asm", line->file);
  TEST_ASSERT_EQUAL_STRING ("main.asm",
                            find (&listing, 0xFFFC, LINE_DATA)->file);
  /* Skipped by "if 0". */
  TEST_ASSERT_NULL (find (&listing, 0xF01D, LINE_DATA));

  listing_free (&listing);
}

/* The listing shows four bytes at most; the rest has to be worked out. */
static void
test_listing_truncated_sequences (void)
{
  static const char text[]
      = "      1  f000\t\t       01 02 03 04*a\t      .byte\t1,2,3,4,5,6\n"
        "      2  f006\t\t       00 00 00 00*b\t      ds\t20\n"
        "      3  f01a\t\t       01 02 03 04*c\t      .byte\t1,2,3,4,5,\"a,b\"\n"
        "      4  fffc\t\t\t\t\t      org\t$fffc\n"
        "      5  fffc\t\t       00 f0 00 f0\t      .word\ta,a\n"
        "      6  ff00\t\t\t\t\t      org\t$ff00\n"
        "      7  ff00\t\t       00 00 00 00*\t      ds\tSIZE\n"
        "      8  ff40\t\t\t\t\t      org\t$ff40\n"
        "      9  ff40\t\t       aa\t\t      .byte\t$aa\n"
        "     10  ff80\t\t       00 00 00 00*\t      align\t64\n";
  Listing listing = { 0 };
  TEST_ASSERT_TRUE (listing_parse (&listing, text, NULL));

  /* From the next address. */
  TEST_ASSERT_EQUAL_UINT32 (6, listing.lines[0].length);
  TEST_ASSERT_EQUAL_UINT32 (20, listing.lines[1].length);
  /* From the source, because an org follows: five numbers and a string. */
  TEST_ASSERT_EQUAL_UINT32 (8, listing.lines[2].length);
  TEST_ASSERT_TRUE (listing.lines[2].length_known);
  TEST_ASSERT_EQUAL_UINT32 (4, listing.lines[4].length);
  /* Unknown: a lower bound, and flagged. */
  TEST_ASSERT_EQUAL_UINT32 (4, listing.lines[6].length);
  TEST_ASSERT_FALSE (listing.lines[6].length_known);
  /* align prints the address after its padding. */
  TEST_ASSERT_EQUAL_INT (LINE_FILL, listing.lines[9].kind);
  TEST_ASSERT_EQUAL_UINT32 (0xFF41, listing.lines[9].physical);
  TEST_ASSERT_EQUAL_UINT32 (0x3F, listing.lines[9].length);

  listing_free (&listing);
}

static void
test_rom_occupancy (void)
{
  static Byte rom[ROM_BYTES];
  static Analysis analysis;
  Listing listing = { 0 };

  power_on ();
  build_rom (rom);
  TEST_ASSERT_TRUE (listing_parse (&listing, listing_text, NULL));
  analysis_run (&analysis, rom, sizeof rom, &listing, &monitor_atari2600);

  TEST_ASSERT_TRUE (analysis.has_listing);
  TEST_ASSERT_EQUAL_size_t (27, analysis.used[ROM_CODE]);
  TEST_ASSERT_EQUAL_size_t (0, analysis.used[ROM_DATA]);
  TEST_ASSERT_EQUAL_size_t (2, analysis.used[ROM_PADDING]);
  /* The three vectors, two of them written with .word. */
  TEST_ASSERT_EQUAL_size_t (6, analysis.used[ROM_RESERVED]);
  /* The zeros of the image are not what makes these bytes free. */
  TEST_ASSERT_EQUAL_size_t (ROM_BYTES - 35, analysis.used[ROM_FREE]);
  TEST_ASSERT_EQUAL_size_t (0, analysis.mismatches);
  TEST_ASSERT_EQUAL_HEX16 (0xF000, analysis.reset);
  TEST_ASSERT_EQUAL_UINT (3, analysis.register_refs[0x00]
                                 + analysis.register_refs[0x02]);

  rom[0] = 0xEA; /* a listing from an older build */
  analysis_run (&analysis, rom, sizeof rom, &listing, &monitor_atari2600);
  TEST_ASSERT_EQUAL_size_t (1, analysis.mismatches);

  analysis_run (&analysis, rom, sizeof rom, NULL, &monitor_atari2600);
  TEST_ASSERT_FALSE (analysis.has_listing);

  analysis_free (&analysis);
  listing_free (&listing);
}

static void
test_ram_overlaps (void)
{
  static Byte rom[ROM_BYTES];
  static Analysis analysis;
  Listing listing = { 0 };

  build_rom (rom);
  TEST_ASSERT_TRUE (listing_parse (&listing, listing_text, NULL));
  analysis_run (&analysis, rom, sizeof rom, &listing, &monitor_atari2600);

  /* pos, alias (both $80), ptr and big. COLOR is only a constant. */
  TEST_ASSERT_EQUAL_size_t (4, analysis.symbol_count);
  TEST_ASSERT_EQUAL_size_t (1, analysis.overlap_count);
  TEST_ASSERT_EQUAL_UINT (13, analysis.ram_declared);
  TEST_ASSERT_EQUAL_STRING ("big", analysis_symbol (&analysis, 0x8C)->name);
  TEST_ASSERT_NULL (analysis_symbol (&analysis, 0x8D));

  analysis_free (&analysis);
  listing_free (&listing);
}

static void
test_access_counters_and_stack (void)
{
  power_on ();
  Monitor *monitor = monitor_create (&monitor_atari2600, NULL);
  TEST_ASSERT_NOT_NULL (monitor);

  for (int i = 0; i < 5; i++)
    TEST_ASSERT_TRUE (atari2600_machine.run_frame ());

  const MonitorStats *stats = &monitor->stats;
  TEST_ASSERT_TRUE (stats->frames >= 4);
  TEST_ASSERT_TRUE (stats->writes[0] >= 4);
  TEST_ASSERT_EQUAL_UINT64 (stats->writes[0], stats->reads[0]);
  TEST_ASSERT_EQUAL_UINT8 (0, stats->value[0]);
  TEST_ASSERT_TRUE (stats->register_writes[0x02] >= 4);
  /* JSR pushes two bytes at $FF and $FE, PHA one at $FD. */
  TEST_ASSERT_TRUE (stats->stack_ready);
  TEST_ASSERT_EQUAL_INT (3, stats->stack_max);
  TEST_ASSERT_TRUE (stats->writes[0x7F] > 0);
  TEST_ASSERT_TRUE (stats->writes[0x7D] > 0);
  TEST_ASSERT_EQUAL_UINT64 (0, stats->writes[0x7C]);

  /* Powering on again starts the counting over. */
  power_on ();
  TEST_ASSERT_EQUAL_UINT64 (0, monitor->stats.instructions);

  monitor_destroy (monitor);
}

/* RAM cleared with TXS and PHA at start-up is not a stack bug. */
static void
test_stack_clear_idiom (void)
{
  static const Byte clear[] = {
    0x78,             /* F000 SEI */
    0xA2, 0x00,       /* F001 LDX #0 */
    0x8A,             /* F003 TXA */
    0xCA,             /* F004 clear: DEX */
    0x9A,             /* F005 TXS */
    0x48,             /* F006 PHA */
    0xD0, 0xFB,       /* F007 BNE clear */
    0x20, 0x0F, 0xF0, /* F009 JSR sub */
    0x4C, 0x09, 0xF0, /* F00C JMP F009 */
    0x60,             /* F00F sub: RTS */
  };
  static Byte rom[ROM_BYTES];
  Atari2600Options options
      = { .break_address = -1, .random_memory = false };

  memcpy (rom, clear, sizeof clear);
  memset (rom + sizeof clear, 0, sizeof rom - sizeof clear);
  rom[0xFFD] = 0xF0;
  rom[0xFFF] = 0xF0;
  write_listing ("");
  atari2600_configure (&options);
  TEST_ASSERT_TRUE (atari2600_insert (rom, sizeof rom));

  Monitor *monitor = monitor_create (&monitor_atari2600, LISTING_PATH);
  TEST_ASSERT_NOT_NULL (monitor);
  for (int i = 0; i < 3; i++)
    atari2600_machine.run_frame ();

  TEST_ASSERT_TRUE (monitor->stats.stack_ready);
  TEST_ASSERT_EQUAL_INT (2, monitor->stats.stack_max);
  TEST_ASSERT_EQUAL_UINT64 (0, monitor->stats.warning_count);

  monitor_destroy (monitor);
  remove (LISTING_PATH);
}

static void
test_monitor_lifecycle (void)
{
  static uint32_t pixels[MONITOR_WIDTH * MONITOR_HEIGHT];

  write_listing ("");
  power_on ();
  Monitor *monitor = monitor_create (&monitor_atari2600, LISTING_PATH);
  TEST_ASSERT_NOT_NULL (monitor);
  TEST_ASSERT_TRUE (monitor->analysis.has_listing);
  atari2600_machine.run_frame ();
  for (int tab = 0; tab < TAB_COUNT; tab++)
    monitor_draw (monitor, (MonitorTab)tab, 1000, pixels);
  TEST_ASSERT_EQUAL_INT (TAB_CPU, monitor_tab_at (90, 5));
  TEST_ASSERT_EQUAL_INT (-1, monitor_tab_at (90, 100));

  /* A rebuilt listing is picked up, and the statistics stay. */
  write_listing ("     31  f100\t\t       00\t\t      .byte\t0\n");
  monitor_check_listing (monitor);
  TEST_ASSERT_EQUAL_size_t (1, monitor->analysis.used[ROM_DATA]);
  TEST_ASSERT_TRUE (monitor->stats.instructions > 0);

  monitor_destroy (monitor);
  monitor_destroy (NULL);
  /* Nothing is left observing. */
  TEST_ASSERT_TRUE (atari2600_machine.run_frame ());

  monitor = monitor_create (&monitor_atari2600, "build/no-such.lst");
  TEST_ASSERT_TRUE (monitor->listing_failed);
  monitor_destroy (monitor);
  remove (LISTING_PATH);
}

/* The monitor must not change what the machine does. */
static void
test_same_execution_with_monitor (void)
{
  static uint32_t pixels[2][TIA_WIDTH * TIA_VISIBLE_LINES];
  Byte ram[2][128];
  QWord cycles[2];
  CPU6502 cpu[2];

  for (int run = 0; run < 2; run++)
    {
      power_on ();
      Monitor *monitor
          = run ? monitor_create (&monitor_atari2600, NULL) : NULL;
      for (int i = 0; i < 20; i++)
        atari2600_machine.run_frame ();
      atari2600_machine.render (pixels[run]);
      cycles[run] = total_cycles_executed;
      cpu[run] = *atari2600_cpu ();
      for (int i = 0; i < 128; i++)
        ram[run][i] = riot_ram_read ((Byte)i);
      monitor_destroy (monitor);
    }

  TEST_ASSERT_EQUAL_UINT64 (cycles[0], cycles[1]);
  TEST_ASSERT_EQUAL_HEX16 (cpu[0].PC, cpu[1].PC);
  TEST_ASSERT_EQUAL_HEX8 (cpu[0].SP, cpu[1].SP);
  TEST_ASSERT_EQUAL_HEX8 (cpu[0].PS, cpu[1].PS);
  TEST_ASSERT_EQUAL_MEMORY (ram[0], ram[1], sizeof ram[0]);
  TEST_ASSERT_EQUAL_MEMORY (pixels[0], pixels[1], sizeof pixels[0]);
}

/* ---- Bank switching ---- */

/* Writes a listing as DASM prints it, and the image it describes. */
typedef struct
{
  Byte rom[32768];
  char text[16384];
  size_t length;
  int number;
} Fixture;

static void
say (Fixture *f, const char *format, ...)
{
  va_list arguments;
  va_start (arguments, format);
  f->length += (size_t)vsnprintf (f->text + f->length,
                                  sizeof f->text - f->length, format,
                                  arguments);
  va_end (arguments);
}

/* A directive or label: no bytes. */
static void
directive (Fixture *f, unsigned at, const char *label, const char *source)
{
  say (f, "%7d  %04x\t\t\t\t   %-10s %s\n", ++f->number, at, label, source);
}

/* A line that emits count bytes, of which DASM shows four. */
static void
emit (Fixture *f, unsigned at, const Byte *bytes, unsigned count,
      const char *label, const char *source)
{
  char shown[16] = "";
  for (unsigned i = 0; i < count && i < 4; i++)
    snprintf (shown + i * 3, 4, "%02x ", bytes[i]);
  if (count > 4)
    shown[11] = '*';
  else if (count > 0)
    shown[strlen (shown) - 1] = '\0';
  say (f, "%7d  %04x\t\t       %s\t   %-10s %s\n", ++f->number, at, shown,
       label, source);
  memcpy (f->rom + at, bytes, count);
}

/*
   Every bank is assembled for $F000 and starts with the same trampoline.
   Bank 0 has code, data made of $00 and $FF, a sprite reserved with ds and
   read by name, padding and free space. The last bank but one is reserved.
*/
static void
build_banks (Fixture *f, unsigned banks)
{
  static const Byte trampoline[] = { 0xAD, 0xF8, 0xFF, 0x4C, 0x10, 0xF0 };
  static const Byte data[] = { 0x00, 0xFF, 0x00, 0xFF, 0x00, 0xFF };
  static const Byte load[] = { 0xBD, 0x1A, 0xF0 };
  static Byte zeros[4096];

  memset (f, 0, sizeof *f);
  memset (f->rom, 0xFF, sizeof f->rom); /* what DASM fills gaps with */
  say (f, "------- FILE banks.asm LEVEL 1 PASS 1\n");

  for (unsigned bank = 0; bank < banks; bank++)
    {
      unsigned at = bank * 4096;
      char name[32], source[64];

      directive (f, at, "", "org\t$0000");
      directive (f, at, "", "rorg\t$f000");
      snprintf (name, sizeof name, "entry%u", bank);
      emit (f, at, trampoline, 3, name, "lda\t$fff8");
      emit (f, at + 3, trampoline + 3, 3, "", "jmp\t$f010");

      if (bank == 0)
        {
          emit (f, at + 6, load, 3, "draw", "lda\tsprite,x");
          emit (f, at + 9, data, sizeof data, "table",
                ".byte\t0,255,0,255,0,255");
          /* DASM prints an align at the address after its padding. */
          say (f, "%7d  %04x\t\t       00 00 00 00*\t\t      align\t2\n",
               ++f->number, at + 26);
          memset (f->rom + at + 15, 0, 11);
          directive (f, at + 26, "", "");
          emit (f, at + 26, zeros, 8, "sprite", "ds\t8");
          emit (f, at + 34, zeros, 30, "", "ds\t30");
          directive (f, at + 64, "", "");
        }
      if (banks > 2 && bank == banks - 2)
        {
          snprintf (source, sizeof source, "ds\t%u,0", 4096 - 6 - 6);
          emit (f, at + 6, zeros, 4096 - 6 - 6, "reserved_bank", source);
          directive (f, at + 4090, "", "");
        }

      directive (f, at + 0xFFA, "", "org\t$0ffa");
      directive (f, at + 0xFFA, "", "rorg\t$fffa");
      static const Byte vectors[] = { 0x00, 0xF0, 0x00, 0xF0, 0x00, 0xF0 };
      emit (f, at + 0xFFA, vectors, 6, "", ".word\tentry,entry,entry");
      directive (f, at + 4096, "", "rend");
    }
}

/* Put the fixture in the machine and analyse it. */
static void
analyse_banks (Fixture *f, unsigned banks, const char *mapper,
               Listing *listing, Analysis *analysis)
{
  Atari2600Options options
      = { .break_address = -1, .random_memory = false, .mapper = mapper };

  build_banks (f, banks);
  atari2600_configure (&options);
  TEST_ASSERT_TRUE (atari2600_insert (f->rom, banks * 4096u));
  TEST_ASSERT_TRUE (listing_parse (listing, f->text, NULL));

  size_t size = 0;
  const Byte *rom = cart_image (&size);
  analysis_run (analysis, rom, size, listing, &monitor_atari2600);
}

static size_t
total (const size_t *used)
{
  size_t sum = 0;
  for (int use = 0; use < ROM_USE_COUNT; use++)
    sum += used[use];
  return sum;
}

static void
check_banks (unsigned banks, const char *name, unsigned hotspots)
{
  static Fixture fixture;
  static Analysis analysis;
  Listing listing = { 0 };

  analyse_banks (&fixture, banks, NULL, &listing, &analysis);

  TEST_ASSERT_EQUAL_STRING (name, analysis.layout.mapper);
  TEST_ASSERT_EQUAL_UINT (banks, analysis.layout.banks);
  TEST_ASSERT_EQUAL_UINT (4096, analysis.layout.bank_size);
  TEST_ASSERT_EQUAL_size_t (0, analysis.mismatches);
  TEST_ASSERT_EQUAL_size_t (0, analysis.outside);
  TEST_ASSERT_EQUAL_size_t (0, analysis.unknown_lengths);
  TEST_ASSERT_EQUAL_size_t (banks * 4096u, total (analysis.used));
  TEST_ASSERT_EQUAL_size_t (0, analysis.used[ROM_UNKNOWN]);

  /* Bank 0: 9 bytes of code, 6 of data and the 8 of the sprite. */
  const RomBank *first = &analysis.banks[0];
  TEST_ASSERT_EQUAL_size_t (9, first->used[ROM_CODE]);
  TEST_ASSERT_EQUAL_size_t (14, first->used[ROM_DATA]);
  TEST_ASSERT_EQUAL_size_t (41, first->used[ROM_PADDING]);
  /* Six vector bytes and the hotspots; on F4 two bytes are both. */
  TEST_ASSERT_EQUAL_size_t (6 + hotspots - (hotspots > 4 ? 2 : 0),
                            first->used[ROM_RESERVED]);
  TEST_ASSERT_EQUAL_HEX16 (0xF000, first->base);
  /* $00 and $FF that the program put there are not free. */
  for (int i = 9; i < 15; i++)
    TEST_ASSERT_EQUAL_UINT8 (ROM_DATA, analysis.map[i]);
  TEST_ASSERT_EQUAL_UINT8 (ROM_FREE, analysis.map[0x100]);

  /* The trampoline is at the same address in every bank, and stays apart. */
  for (unsigned bank = 0; bank < banks; bank++)
    {
      const RomRange *found = NULL;
      for (size_t i = 0; i < analysis.range_count; i++)
        if (analysis.ranges[i].bank == bank
            && analysis.ranges[i].start == bank * 4096u)
          found = &analysis.ranges[i];
      TEST_ASSERT_NOT_NULL (found);
      TEST_ASSERT_EQUAL_HEX32 (0xF000, found->logical);
      TEST_ASSERT_EQUAL_UINT8 (ROM_CODE, found->use);
      char entry[16];
      snprintf (entry, sizeof entry, "entry%u", bank);
      TEST_ASSERT_EQUAL_STRING (entry, found->symbol);
    }
  for (size_t i = 0; i < analysis.range_count; i++)
    TEST_ASSERT_EQUAL_UINT (analysis.ranges[i].bank,
                            (analysis.ranges[i].end - 1) / 4096);

  if (banks > 2)
    {
      const RomBank *reserved = &analysis.banks[banks - 2];
      TEST_ASSERT_EQUAL_size_t (6, reserved->used[ROM_CODE]);
      TEST_ASSERT_EQUAL_size_t (4096 - 6, reserved->used[ROM_RESERVED]);
      TEST_ASSERT_EQUAL_size_t (0, reserved->used[ROM_FREE]);
      /* A padded image is far from full. */
      TEST_ASSERT_TRUE (analysis.used[ROM_FREE] > banks * 4096u / 2);
    }

  analysis_free (&analysis);
  listing_free (&listing);
}

/* F8: two hotspots and six vector bytes, $FF8-$FFF. */
static void
test_bank_analysis_f8 (void)
{
  check_banks (2, "f8", 2);
}

static void
test_bank_analysis_f6 (void)
{
  check_banks (4, "f6", 4);
}

/* F4: the eight hotspots $FF4-$FFB cover two vector bytes. */
static void
test_bank_analysis_f4 (void)
{
  check_banks (8, "f4", 8);
}

static void
test_superchip_ram_is_reserved (void)
{
  static Fixture fixture;
  static Analysis analysis;
  Listing listing = { 0 };

  analyse_banks (&fixture, 8, "f4sc", &listing, &analysis);
  TEST_ASSERT_EQUAL_STRING ("f4sc", analysis.layout.mapper);
  TEST_ASSERT_EQUAL_UINT8 (ROM_RESERVED, analysis.map[5 * 4096 + 200]);
  TEST_ASSERT_EQUAL_UINT8 (ROM_FREE, analysis.map[5 * 4096 + 0x200]);

  analysis_free (&analysis);
  listing_free (&listing);
}

/* A listing that leaves bytes out cannot call the rest free. */
static void
test_unknown_is_not_free (void)
{
  static Fixture fixture;
  static Analysis analysis;
  Listing listing = { 0 };

  build_banks (&fixture, 2);
  Atari2600Options options = { .break_address = -1 };
  atari2600_configure (&options);
  fixture.rom[0x200] = 0x42; /* something the listing does not mention */
  TEST_ASSERT_TRUE (atari2600_insert (fixture.rom, 8192));
  TEST_ASSERT_TRUE (listing_parse (&listing, fixture.text, NULL));

  size_t size = 0;
  const Byte *rom = cart_image (&size);
  analysis_run (&analysis, rom, size, &listing, &monitor_atari2600);
  TEST_ASSERT_EQUAL_UINT8 (ROM_UNKNOWN, analysis.map[0x200]);
  TEST_ASSERT_EQUAL_UINT8 (ROM_UNKNOWN, analysis.map[0x100]);
  TEST_ASSERT_EQUAL_UINT8 (ROM_FREE, analysis.map[4096 + 0x100]);

  /* Without any listing only the hardware's bytes are known. */
  analysis_run (&analysis, rom, size, NULL, &monitor_atari2600);
  TEST_ASSERT_EQUAL_size_t (16, analysis.used[ROM_RESERVED]);
  TEST_ASSERT_EQUAL_size_t (8192 - 16, analysis.used[ROM_UNKNOWN]);
  TEST_ASSERT_EQUAL_size_t (0, analysis.used[ROM_FREE]);

  analysis_free (&analysis);
  listing_free (&listing);
}

static void
test_small_cartridges (void)
{
  static Byte rom[4096];
  static Analysis analysis;
  Atari2600Options options = { .break_address = -1 };

  for (size_t size = 2048; size <= 4096; size *= 2)
    {
      atari2600_configure (&options);
      TEST_ASSERT_TRUE (atari2600_insert (rom, size));
      analysis_run (&analysis, rom, size, NULL, &monitor_atari2600);
      TEST_ASSERT_EQUAL_STRING (size == 2048 ? "2k" : "4k",
                                analysis.layout.mapper);
      TEST_ASSERT_EQUAL_UINT (1, analysis.layout.banks);
      TEST_ASSERT_EQUAL_UINT (size, analysis.layout.bank_size);
      TEST_ASSERT_EQUAL_size_t (6, analysis.used[ROM_RESERVED]);
    }
  analysis_free (&analysis);
}

/* The listing gives the origin; rorg says where the CPU sees it. */
static void
test_listing_logical_addresses (void)
{
  static const char text[]
      = "      1  0000\t\t\t\t\t      rorg\t$f000\n"
        "      2  0000\t\t       00 f0\t   a\t      .word\ta\n"
        "      3  0020\t\t\t\t\t      org\t$20\n"
        "      4  0020\t\t       02 f0\t   b\t      .word\tb\n"
        "      5  0022\t\t\t\t\t      rend\n"
        "      6  0022\t\t       22 00\t   c\t      .word\tc\n";
  Listing listing = { 0 };
  TEST_ASSERT_TRUE (listing_parse (&listing, text, NULL));

  TEST_ASSERT_EQUAL_HEX32 (0x0000, listing.lines[1].physical);
  TEST_ASSERT_EQUAL_HEX32 (0xF000, listing.lines[1].logical);
  /* org does not move the relocated counter. */
  TEST_ASSERT_EQUAL_HEX32 (0x0020, listing.lines[3].physical);
  TEST_ASSERT_EQUAL_HEX32 (0xF002, listing.lines[3].logical);
  TEST_ASSERT_EQUAL_HEX32 (0x0022, listing.lines[5].logical);
  listing_free (&listing);
}

/* Looking at another bank leaves the cartridge alone. */
static void
test_inspection_does_not_switch_banks (void)
{
  static uint32_t pixels[MONITOR_WIDTH * MONITOR_HEIGHT];
  static Fixture fixture;

  build_banks (&fixture, 8);
  Atari2600Options options = { .break_address = -1 };
  atari2600_configure (&options);
  TEST_ASSERT_TRUE (atari2600_insert (fixture.rom, 32768));
  FILE *file = fopen (LISTING_PATH, "wb");
  TEST_ASSERT_NOT_NULL (file);
  fputs (fixture.text, file);
  fclose (file);

  Monitor *monitor = monitor_create (&monitor_atari2600, LISTING_PATH);
  TEST_ASSERT_NOT_NULL (monitor);
  int active = cart_bank ();
  TEST_ASSERT_EQUAL_UINT ((unsigned)active, monitor_rom_bank (monitor));
  TEST_ASSERT_TRUE (cart_bank_mapped ((unsigned)active));

  for (int bank = 0; bank < 8; bank++)
    for (int source = 0; source < 2; source++)
      {
        monitor->rom_bank = bank;
        monitor->rom_source = source != 0;
        monitor_draw (monitor, TAB_ROM, 1000, pixels);
        monitor_draw (monitor, TAB_OVERVIEW, 0, pixels);
        TEST_ASSERT_EQUAL_INT (active, cart_bank ());
      }
  TEST_ASSERT_EQUAL_INT (3, monitor_bank_at (monitor, 100, 68 + 3 * 11 + 2));
  TEST_ASSERT_EQUAL_INT (-1, monitor_bank_at (monitor, 100, 40));

  monitor_destroy (monitor);
  remove (LISTING_PATH);
}

void
test_all_monitor (void)
{
  RUN_TEST (test_small_cartridges);
  RUN_TEST (test_listing_logical_addresses);
  RUN_TEST (test_bank_analysis_f8);
  RUN_TEST (test_bank_analysis_f6);
  RUN_TEST (test_bank_analysis_f4);
  RUN_TEST (test_superchip_ram_is_reserved);
  RUN_TEST (test_unknown_is_not_free);
  RUN_TEST (test_inspection_does_not_switch_banks);
  RUN_TEST (test_listing_parsing);
  RUN_TEST (test_listing_truncated_sequences);
  RUN_TEST (test_rom_occupancy);
  RUN_TEST (test_ram_overlaps);
  RUN_TEST (test_access_counters_and_stack);
  RUN_TEST (test_stack_clear_idiom);
  RUN_TEST (test_monitor_lifecycle);
  RUN_TEST (test_same_execution_with_monitor);
}
