#include "test_monitor.h"

#include "atari2600.h"
#include "machine.h"
#include "monitor.h"
#include "riot.h"
#include "tia.h"
#include "unity.h"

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

  build_rom (rom);
  TEST_ASSERT_TRUE (listing_parse (&listing, listing_text, NULL));
  analysis_run (&analysis, rom, sizeof rom, &listing, &monitor_atari2600);

  TEST_ASSERT_TRUE (analysis.has_listing);
  TEST_ASSERT_EQUAL_size_t (27, analysis.used[ROM_CODE]);
  TEST_ASSERT_EQUAL_size_t (4, analysis.used[ROM_DATA]);
  TEST_ASSERT_EQUAL_size_t (2, analysis.used[ROM_PADDING]);
  /* The zeros of the image are not what makes these bytes free. */
  TEST_ASSERT_EQUAL_size_t (ROM_BYTES - 33, analysis.used[ROM_FREE]);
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
  TEST_ASSERT_EQUAL_size_t (5, monitor->analysis.used[ROM_DATA]);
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

void
test_all_monitor (void)
{
  RUN_TEST (test_listing_parsing);
  RUN_TEST (test_listing_truncated_sequences);
  RUN_TEST (test_rom_occupancy);
  RUN_TEST (test_ram_overlaps);
  RUN_TEST (test_access_counters_and_stack);
  RUN_TEST (test_stack_clear_idiom);
  RUN_TEST (test_monitor_lifecycle);
  RUN_TEST (test_same_execution_with_monitor);
}
