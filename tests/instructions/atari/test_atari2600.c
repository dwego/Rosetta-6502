#include "test_atari2600.h"

#include "atari2600.h"
#include "cart.h"
#include "riot.h"
#include "tia.h"
#include "unity.h"

static uint32_t pixels[TIA_WIDTH * TIA_VISIBLE_LINES];

static void
test_riot_timer (void)
{
  riot_reset ();
  riot_io_write (0x0296, 10, 100); /* TIM64T */
  TEST_ASSERT_EQUAL_UINT8 (9, riot_io_read (0x0284, 101));
  TEST_ASSERT_EQUAL_UINT8 (8, riot_io_read (0x0284, 165));
  TEST_ASSERT_EQUAL_UINT8 (0, riot_io_read (0x0284, 100 + 640));
  TEST_ASSERT_EQUAL_UINT8 (0, riot_io_read (0x0285, 100 + 640));
  TEST_ASSERT_EQUAL_UINT8 (0x80, riot_io_read (0x0285, 100 + 641));
  TEST_ASSERT_EQUAL_UINT8 (0xFF, riot_io_read (0x0284, 100 + 641));
}

static void
test_bank_switching (void)
{
  static Byte image[8192];
  image[0x0000] = 0x11;
  image[0x1000] = 0x22;

  TEST_ASSERT_TRUE (atari2600_insert (image, sizeof image));
  TEST_ASSERT_EQUAL_HEX8 (0x22, atari2600_peek (0xF000));
  cart_read (0x1FF8);
  TEST_ASSERT_EQUAL_HEX8 (0x11, atari2600_peek (0xF000));
  cart_read (0x1FF9);
  TEST_ASSERT_EQUAL_HEX8 (0x22, atari2600_peek (0xF000));
}

/* A sprite placed by a write at a known beam position shows up there. */
static void
test_player_position (void)
{
  const QWord line = 40 * TIA_LINE_CLOCKS;

  tia_reset ();
  tia_write (0x06, 0x0E);             /* COLUP0 */
  tia_run_to (line + TIA_HBLANK + 20);
  tia_write (0x10, 0);                /* RESP0 */
  tia_write (0x1B, 0x80);             /* GRP0: leftmost pixel */
  tia_run_to (line + 2 * TIA_LINE_CLOCKS);
  tia_write (0x00, 2);                /* VSYNC ends the frame */
  tia_render (pixels);

  /* The first copy only appears from the line after RESP0. */
  const uint32_t *same = &pixels[(40 - TIA_FIRST_LINE) * TIA_WIDTH];
  TEST_ASSERT_EQUAL_HEX32 (0xFF000000, same[25]);

  const uint32_t *row = &pixels[(41 - TIA_FIRST_LINE) * TIA_WIDTH];
  TEST_ASSERT_EQUAL_HEX32 (0xFF000000, row[24]);
  TEST_ASSERT_TRUE (row[25] != 0xFF000000);
  TEST_ASSERT_EQUAL_HEX32 (0xFF000000, row[26]);
}

/* A playfield write inside a 4-pixel block waits for the next block. */
static void
test_playfield_block_latch (void)
{
  const QWord line = 40 * TIA_LINE_CLOCKS;

  tia_reset ();
  tia_write (0x08, 0x0E);             /* COLUPF */
  tia_write (0x0D, 0xF0);             /* PF0: pixels 0-15 */
  tia_run_to (line + TIA_HBLANK + 6); /* inside the block 4-7 */
  tia_write (0x0D, 0x00);
  tia_run_to (line + TIA_LINE_CLOCKS);
  tia_write (0x0D, 0xF0);
  tia_run_to (line + TIA_LINE_CLOCKS + TIA_HBLANK + 8); /* too late for 8 */
  tia_write (0x0D, 0x00);
  tia_run_to (line + 2 * TIA_LINE_CLOCKS);
  tia_write (0x00, 2);
  tia_render (pixels);

  const uint32_t *next = &pixels[(41 - TIA_FIRST_LINE) * TIA_WIDTH];
  TEST_ASSERT_TRUE (next[11] != 0xFF000000);
  TEST_ASSERT_EQUAL_HEX32 (0xFF000000, next[12]);

  const uint32_t *row = &pixels[(40 - TIA_FIRST_LINE) * TIA_WIDTH];
  TEST_ASSERT_TRUE (row[7] != 0xFF000000);
  TEST_ASSERT_EQUAL_HEX32 (0xFF000000, row[8]);
}

static void
test_collision (void)
{
  tia_reset ();
  tia_write (0x0D, 0xF0); /* PF0 */
  tia_write (0x1F, 2);    /* ball, at x = 0 after reset */
  tia_run_to (TIA_LINE_CLOCKS);
  TEST_ASSERT_EQUAL_HEX8 (0x80, tia_read (0x06) & 0x80); /* BL-PF */
  tia_write (0x2C, 0);
  TEST_ASSERT_EQUAL_HEX8 (0x00, tia_read (0x06) & 0x80);
}

/* HMOVE right after WSYNC moves by the signed high nibble of HMxx. */
static void
test_hmove (void)
{
  static const Byte motion[] = { 0x70, 0x10, 0x00, 0xF0, 0x80 };
  static const int moved[] = { -7, -1, 0, 1, 8 };

  for (int i = 0; i < 5; i++)
    {
      const QWord line = 40 * TIA_LINE_CLOCKS;

      tia_reset ();
      tia_write (0x06, 0x0E);
      tia_run_to (line + TIA_HBLANK + 75);
      tia_write (0x10, 0); /* player at 80 */
      tia_write (0x1B, 0x80);
      tia_write (0x20, motion[i]);
      tia_run_to (line + TIA_LINE_CLOCKS + 9);
      tia_write (0x2A, 0);
      tia_run_to (line + 3 * TIA_LINE_CLOCKS);
      tia_write (0x00, 2);
      tia_render (pixels);

      const uint32_t *row = &pixels[(42 - TIA_FIRST_LINE) * TIA_WIDTH];
      TEST_ASSERT_TRUE_MESSAGE (row[80 + moved[i]] != 0xFF000000, "HMOVE");
    }
}

/* HMOVE at the end of a line with HMxx = 0 moves 8 pixels left. */
static void
test_late_hmove (void)
{
  const QWord line = 40 * TIA_LINE_CLOCKS;

  tia_reset ();
  tia_write (0x06, 0x0E);
  tia_run_to (line + TIA_HBLANK + 75);
  tia_write (0x10, 0); /* player at 80 */
  tia_write (0x1B, 0x80);
  tia_run_to (line + TIA_LINE_CLOCKS + 73 * 3);
  tia_write (0x2A, 0);
  tia_run_to (line + 4 * TIA_LINE_CLOCKS);
  tia_write (0x00, 2);
  tia_render (pixels);

  const uint32_t *row = &pixels[(43 - TIA_FIRST_LINE) * TIA_WIDTH];
  TEST_ASSERT_TRUE (row[72] != 0xFF000000);
}

static void
test_cartridge_ram (void)
{
  static Byte image[8192];
  Atari2600Options options = { .mapper = "f8sc", .break_address = -1 };

  atari2600_configure (&options);
  TEST_ASSERT_TRUE (atari2600_insert (image, sizeof image));
  TEST_ASSERT_TRUE (cart_write (0x1005, 0x5A));
  TEST_ASSERT_EQUAL_HEX8 (0x5A, atari2600_peek (0xF085));

  options.mapper = NULL;
  atari2600_configure (&options);
}

void
test_all_atari2600 (void)
{
  RUN_TEST (test_riot_timer);
  RUN_TEST (test_bank_switching);
  RUN_TEST (test_player_position);
  RUN_TEST (test_collision);
  RUN_TEST (test_playfield_block_latch);
  RUN_TEST (test_hmove);
  RUN_TEST (test_late_hmove);
  RUN_TEST (test_cartridge_ram);
}
