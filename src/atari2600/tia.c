#include "tia.h"

enum
{
  VSYNC = 0x00, VBLANK, WSYNC, RSYNC, NUSIZ0, NUSIZ1, COLUP0, COLUP1, COLUPF,
  COLUBK, CTRLPF, REFP0, REFP1, PF0, PF1, PF2, RESP0, RESP1, RESM0, RESM1,
  RESBL, AUDC0, AUDC1, AUDF0, AUDF1, AUDV0, AUDV1, GRP0, GRP1, ENAM0, ENAM1,
  ENABL, HMP0, HMP1, HMM0, HMM1, HMBL, VDELP0, VDELP1, VDELBL, RESMP0, RESMP1,
  HMOVE, HMCLR, CXCLR
};

/* Movable objects, in the order of their RESxx and HMxx registers. */
enum { P0, P1, M0, M1, BL, OBJECTS };

typedef struct
{
  unsigned divider;
  unsigned poly4, poly5, poly9;
  unsigned clock31, clock6;
  Byte output;
} Voice;

static struct
{
  Byte reg[64];
  int position[OBJECTS];
  Byte old_grp0, old_grp1, old_enabl;
  uint16_t collisions;
  QWord clock;
  int line;
  bool wsync, frame_done, comb, fire;
  bool playfield; /* latched for the current 4-pixel block */
  bool hidden[OBJECTS]; /* main copy waits a line after RESxx */
  unsigned moving;      /* objects still receiving HMOVE pulses */
  int hm_count;
  QWord hm_next;
  int frame_lines;
  Byte latch[2]; /* INPT4/5 latched low */
  bool fire1;
  Byte paddle_position;
  bool paddle;
  int dumped_line; /* line where the paddle capacitor began charging */
  Voice voice[2];
} tia;

static bool pal;
static Byte screen[TIA_MAX_LINES][TIA_WIDTH];
static Byte shown[TIA_MAX_LINES][TIA_WIDTH];
/* The three frames before shown, newest first. */
static Byte older[3][TIA_MAX_LINES][TIA_WIDTH];
static bool phosphor;
static int16_t samples[2 * TIA_MAX_LINES * 2];
static size_t sample_count;

void
tia_reset (void)
{
  memset (&tia, 0, sizeof tia);
  memset (screen, 0, sizeof screen);
  memset (shown, 0, sizeof shown);
  memset (older, 0, sizeof older);
  sample_count = 0;
  for (int i = 0; i < 2; i++)
    tia.voice[i].poly4 = tia.voice[i].poly5 = tia.voice[i].poly9 = 0x1FF;
}

/* ---- Video ---- */

static bool
playfield_pixel (int x)
{
  int half = x / 4;
  if (half >= 20)
    half = tia.reg[CTRLPF] & 1 ? 39 - half : half - 20;

  if (half < 4)
    return tia.reg[PF0] & (0x10 << half);
  if (half < 12)
    return tia.reg[PF1] & (0x80 >> (half - 4));
  return tia.reg[PF2] & (1 << (half - 12));
}

/* Offsets of the copies selected by NUSIZ, as a bit per 16 pixels. */
static const Byte copies[8] = { 0x01, 0x03, 0x05, 0x07, 0x11, 0x01, 0x15, 0x01 };

static bool
player_pixel (int n, int x)
{
  Byte graphics = n == 0 ? (tia.reg[VDELP0] & 1 ? tia.old_grp0 : tia.reg[GRP0])
                         : (tia.reg[VDELP1] & 1 ? tia.old_grp1 : tia.reg[GRP1]);
  if (graphics == 0)
    return false;

  int size = tia.reg[NUSIZ0 + n] & 7;
  int offset = (x - tia.position[P0 + n] + TIA_WIDTH) % TIA_WIDTH;
  int scale = size == 5 ? 2 : size == 7 ? 4 : 1;
  if (scale > 1)
    offset--; /* stretched players start one pixel late */

  for (int copy = 0; copy < 5; copy++)
    {
      int d = offset - copy * 16;
      if (copy == 0 && tia.hidden[P0 + n])
        continue;
      if ((copies[size] & (1 << copy)) && d >= 0 && d < 8 * scale)
        {
          int bit = d / scale;
          return graphics & (tia.reg[REFP0 + n] & 8 ? 1 << bit : 0x80 >> bit);
        }
    }

  return false;
}

static bool
missile_pixel (int n, int x)
{
  if (!(tia.reg[ENAM0 + n] & 2) || (tia.reg[RESMP0 + n] & 2))
    return false;

  int size = tia.reg[NUSIZ0 + n] & 7;
  int width = 1 << ((tia.reg[NUSIZ0 + n] >> 4) & 3);
  int offset = (x - tia.position[M0 + n] + TIA_WIDTH) % TIA_WIDTH;

  for (int copy = 0; copy < 5; copy++)
    {
      int d = offset - copy * 16;
      if (copy == 0 && tia.hidden[M0 + n])
        continue;
      if ((copies[size] & (1 << copy)) && d >= 0 && d < width)
        return true;
    }

  return false;
}

static bool
ball_pixel (int x)
{
  Byte enabled = tia.reg[VDELBL] & 1 ? tia.old_enabl : tia.reg[ENABL];
  int width = 1 << ((tia.reg[CTRLPF] >> 4) & 3);
  int offset = (x - tia.position[BL] + TIA_WIDTH) % TIA_WIDTH;

  return (enabled & 2) && offset < width;
}

static void
draw_pixel (int x)
{
  /* The chip reads the playfield once every 4 pixels. */
  if (x % 4 == 0)
    tia.playfield = playfield_pixel (x);

  bool pf = tia.playfield;
  bool bl = ball_pixel (x);
  bool p0 = player_pixel (0, x), p1 = player_pixel (1, x);
  bool m0 = missile_pixel (0, x), m1 = missile_pixel (1, x);

  /* One bit per collision latch pair: register * 2 + (bit 7 ? 1 : 0). */
  const bool hits[15] = { m0 && p0, m0 && p1, m1 && p1, m1 && p0, p0 && bl,
                          p0 && pf, p1 && bl, p1 && pf, m0 && bl, m0 && pf,
                          m1 && bl, m1 && pf, false,    bl && pf, m0 && m1 };
  for (int i = 0; i < 15; i++)
    if (hits[i])
      tia.collisions |= (uint16_t)(1u << i);
  if (p0 && p1)
    tia.collisions |= 1u << 15;

  Byte control = tia.reg[CTRLPF];
  Byte pf_color = tia.reg[COLUPF];
  if ((control & 6) == 2) /* score mode, unless the playfield has priority */
    pf_color = tia.reg[x < TIA_WIDTH / 2 ? COLUP0 : COLUP1];

  Byte color = tia.reg[COLUBK];
  if ((control & 4) && (pf || bl))
    color = tia.reg[COLUPF];
  else if (p0 || m0)
    color = tia.reg[COLUP0];
  else if (p1 || m1)
    color = tia.reg[COLUP1];
  else if (bl)
    color = tia.reg[COLUPF];
  else if (pf)
    color = pf_color;

  screen[tia.line][x] = color >> 1;
}

/* ---- Sound ---- */

static unsigned
shift (unsigned *poly, int bits, int tap)
{
  unsigned feedback = (*poly ^ (*poly >> tap)) & 1;
  *poly = (*poly >> 1) | (feedback << (bits - 1));
  return *poly & 1;
}

static void
clock_voice (Voice *v, Byte control, Byte frequency)
{
  if (v->divider++ < (frequency & 0x1Fu))
    return;
  v->divider = 0;

  v->clock31 = (v->clock31 + 1) % 31;
  v->clock6 = (v->clock6 + 1) % 6;
  bool tick31 = v->clock31 == 0 || v->clock31 == 18;

  switch (control & 0x0F)
    {
    case 0x1: v->output = shift (&v->poly4, 4, 1); break;
    case 0x2: if (tick31) v->output = shift (&v->poly4, 4, 1); break;
    case 0x3: if (shift (&v->poly5, 5, 2)) v->output = shift (&v->poly4, 4, 1); break;
    case 0x4: case 0x5: v->output ^= 1; break;
    case 0x6: case 0xA: v->output = v->clock31 < 18; break;
    case 0x7: case 0x9: v->output = shift (&v->poly5, 5, 2); break;
    case 0x8: v->output = shift (&v->poly9, 9, 4); break;
    case 0xC: case 0xD: v->output = v->clock6 < 3; break;
    case 0xE: if (v->clock6 % 3 == 0) v->output = v->clock31 < 18; break;
    case 0xF: if (v->clock6 % 3 == 0) v->output = shift (&v->poly5, 5, 2); break;
    default: v->output = 1; break; /* 0 and B: steady level */
    }
}

static void
make_sample (void)
{
  int level = 0;

  for (int i = 0; i < 2; i++)
    {
      clock_voice (&tia.voice[i], tia.reg[AUDC0 + i], tia.reg[AUDF0 + i]);
      level += (tia.voice[i].output ? 1 : -1) * (tia.reg[AUDV0 + i] & 0x0F);
    }

  if (sample_count < sizeof samples / sizeof samples[0])
    samples[sample_count++] = (int16_t)(level * 250);
}

/* ---- Beam ---- */

static void
end_frame (void)
{
  memcpy (older[2], older[1], sizeof older[0]);
  memcpy (older[1], older[0], sizeof older[0]);
  memcpy (older[0], shown, sizeof older[0]);
  memcpy (shown, screen, sizeof shown);
  memset (screen, 0, sizeof screen);
  tia.frame_lines = tia.line;
  tia.line = 0;
  tia.dumped_line -= tia.frame_lines;
  tia.frame_done = true;
}

/*
   HMOVE: every 4 clocks a 4-bit counter is compared with each HMxx. Until
   they match, the object gets an extra clock, which only has an effect while
   the beam is blanked.
*/
static void
hmove_step (int column)
{
  bool blanked = column < TIA_HBLANK + (tia.comb ? 8 : 0);

  for (int object = 0; object < OBJECTS; object++)
    {
      if (!(tia.moving & (1u << object)))
        continue;

      if (tia.hm_count == ((tia.reg[HMP0 + object] >> 4) ^ 8))
        tia.moving &= ~(1u << object);
      else if (blanked)
        tia.position[object]
            = (tia.position[object] + TIA_WIDTH - 1) % TIA_WIDTH;
    }

  if (++tia.hm_count > 15)
    tia.moving = 0;
  tia.hm_next += 4;
}

void
tia_run_to (QWord clock)
{
  for (; tia.clock < clock; tia.clock++)
    {
      int column = (int)(tia.clock % TIA_LINE_CLOCKS);
      int x = column - TIA_HBLANK;

      if (column == 0 || column == TIA_LINE_CLOCKS / 2)
        make_sample ();

      if (tia.moving && tia.clock >= tia.hm_next)
        hmove_step (column);

      if (x >= 0 && !(tia.reg[VBLANK] & 2) && !(tia.comb && x < 8))
        draw_pixel (x);

      if (column == TIA_LINE_CLOCKS - 1)
        {
          tia.comb = false;
          memset (tia.hidden, 0, sizeof tia.hidden);
          /* A program that never syncs still gets frames. */
          if (++tia.line >= TIA_MAX_LINES)
            end_frame ();
        }
    }
}

/* ---- Registers ---- */

static void
reset_object (int object)
{
  int x = (int)(tia.clock % TIA_LINE_CLOCKS) - TIA_HBLANK;
  bool player = object == P0 || object == P1;

  if (x < (tia.comb ? 8 : 0))
    tia.position[object] = (tia.comb ? 8 : 0) + (player ? 3 : 2);
  else
    tia.position[object] = (x + (player ? 5 : 4)) % TIA_WIDTH;

  tia.hidden[object] = object != BL;
}

/* Colour clocks between the CPU write and its effect on the picture. */
static unsigned
write_delay (Byte reg)
{
  switch (reg)
    {
    case PF0: case PF1: case PF2:
      return 2;
    case REFP0: case REFP1: case GRP0: case GRP1:
    case ENAM0: case ENAM1: case ENABL:
      return 1;
    default:
      return 0;
    }
}

void
tia_write (Byte reg, Byte data)
{
  reg &= 0x3F;

  if (write_delay (reg) > 0)
    tia_run_to (tia.clock + write_delay (reg));

  Byte previous = tia.reg[reg];
  tia.reg[reg] = data;

  switch (reg)
    {
    case VSYNC:
      if ((data & 2) && !(previous & 2))
        end_frame ();
      break;
    case VBLANK:
      if (!(data & 0x40))
        tia.latch[0] = tia.latch[1] = 0;
      if ((previous & 0x80) && !(data & 0x80))
        tia.dumped_line = tia.line;
      break;
    case WSYNC:
      tia.wsync = true;
      break;
    case RESP0: case RESP1: case RESM0: case RESM1: case RESBL:
      reset_object (reg - RESP0);
      break;
    case GRP0:
      tia.old_grp1 = tia.reg[GRP1];
      break;
    case GRP1:
      tia.old_grp0 = tia.reg[GRP0];
      tia.old_enabl = tia.reg[ENABL];
      break;
    case RESMP0: case RESMP1:
      if ((previous & 2) && !(data & 2))
        tia.position[M0 + reg - RESMP0]
            = (tia.position[P0 + reg - RESMP0] + 4) % TIA_WIDTH;
      break;
    case HMOVE:
      /* During horizontal blank it lengthens the blank by 8 pixels. */
      if (tia.clock % TIA_LINE_CLOCKS < TIA_HBLANK && !tia.comb)
        {
          tia.comb = true;
          for (int object = 0; object < OBJECTS; object++)
            tia.position[object] = (tia.position[object] + 8) % TIA_WIDTH;
        }
      tia.moving = (1u << OBJECTS) - 1;
      tia.hm_count = 0;
      /* The first pulse comes a few clocks after the strobe. */
      tia.hm_next = tia.clock + 9;
      break;
    case HMCLR:
      memset (&tia.reg[HMP0], 0, OBJECTS);
      break;
    case CXCLR:
      tia.collisions = 0;
      break;
    default:
      break;
    }
}

/* A paddle reads high once its capacitor has charged. */
static Byte
paddle_level (void)
{
  if (!tia.paddle || (tia.reg[VBLANK] & 0x80))
    return 0;
  return tia.line - tia.dumped_line >= tia.paddle_position * 200 / 255 ? 0x80
                                                                      : 0;
}

Byte
tia_read (Byte reg)
{
  Byte low = reg & 0x3F; /* undriven bits keep the address on the bus */
  reg &= 0x0F;

  if (reg < 8)
    {
      Byte value = (tia.collisions >> (reg * 2)) & 3;
      return (Byte)(value << 6) | low;
    }

  if (reg == 0x08)
    return paddle_level () | low;

  if (reg == 0x0C || reg == 0x0D)
    {
      int n = reg - 0x0C;
      bool pressed = n == 0 ? tia.fire : tia.fire1;
      if (pressed && (tia.reg[VBLANK] & 0x40))
        tia.latch[n] = 1;
      return (pressed || tia.latch[n] ? 0 : 0x80) | low;
    }

  return low;
}

void
tia_set_fire (bool player0, bool player1)
{
  tia.fire = player0;
  tia.fire1 = player1;
  if (tia.reg[VBLANK] & 0x40)
    {
      tia.latch[0] |= player0;
      tia.latch[1] |= player1;
    }
}

void
tia_set_paddle (bool connected, Byte position)
{
  tia.paddle = connected;
  tia.paddle_position = position;
}

void
tia_set_pal (bool enabled)
{
  pal = enabled;
}

bool
tia_take_frame (void)
{
  bool done = tia.frame_done;
  tia.frame_done = false;
  return done;
}

bool
tia_take_wsync (void)
{
  bool wsync = tia.wsync;
  tia.wsync = false;
  return wsync;
}

int
tia_frame_lines (void)
{
  return tia.frame_lines;
}

int
tia_line (void)
{
  return tia.line;
}

int
tia_column (void)
{
  return (int)(tia.clock % TIA_LINE_CLOCKS);
}

void
tia_describe (char *out, size_t size)
{
  snprintf (out, size,
            "line %d, clock %d | x: P0=%d P1=%d M0=%d M1=%d BL=%d\n"
            "GRP0=%02X GRP1=%02X PF=%02X %02X %02X colour: P0=%02X P1=%02X "
            "PF=%02X BK=%02X VBLANK=%02X",
            tia.line, tia_column (), tia.position[P0], tia.position[P1],
            tia.position[M0], tia.position[M1], tia.position[BL], tia.reg[GRP0],
            tia.reg[GRP1], tia.reg[PF0], tia.reg[PF1], tia.reg[PF2],
            tia.reg[COLUP0], tia.reg[COLUP1], tia.reg[COLUPF],
            tia.reg[COLUBK], tia.reg[VBLANK]);
}

/* The usual emulator rendering of the NTSC colours: 16 hues, 8 levels. A real
   console's colours vary with the TV. */
static const uint32_t palette[128] = {
  0x000000, 0x4A4A4A, 0x6F6F6F, 0x8E8E8E,
  0xAAAAAA, 0xC0C0C0, 0xD6D6D6, 0xECECEC,
  0x484800, 0x69690F, 0x86861D, 0xA2A22A,
  0xBBBB35, 0xD2D240, 0xE8E84A, 0xFCFC54,
  0x7C2C00, 0x904811, 0xA26221, 0xB47A30,
  0xC3903D, 0xD2A44A, 0xDFB755, 0xECC860,
  0x901C00, 0xA33915, 0xB55328, 0xC66C3A,
  0xD5824A, 0xE39759, 0xF0AA67, 0xFCBC74,
  0x940000, 0xA71A1A, 0xB83232, 0xC84848,
  0xD65C5C, 0xE46F6F, 0xF08080, 0xFC9090,
  0x840064, 0x97197A, 0xA8308F, 0xB846A2,
  0xC659B3, 0xD46CC3, 0xE07CD2, 0xEC8CE0,
  0x500084, 0x68199A, 0x7D30AD, 0x9246C0,
  0xA459D0, 0xB56CE0, 0xC57CEE, 0xD48CFC,
  0x140090, 0x331AA3, 0x4E32B5, 0x6848C6,
  0x7F5CD5, 0x956FE3, 0xA980F0, 0xBC90FC,
  0x000094, 0x181AA7, 0x2D32B8, 0x4248C8,
  0x545CD6, 0x656FE4, 0x7580F0, 0x8490FC,
  0x001C88, 0x183B9D, 0x2D57B0, 0x4272C2,
  0x548AD2, 0x65A0E1, 0x75B5EF, 0x84C8FC,
  0x003064, 0x185080, 0x2D6D98, 0x4288B0,
  0x54A0C5, 0x65B7D9, 0x75CCEB, 0x84E0FC,
  0x004030, 0x18624E, 0x2D8169, 0x429E82,
  0x54B899, 0x65D1AE, 0x75E7C2, 0x84FCD4,
  0x004400, 0x1A661A, 0x328432, 0x48A048,
  0x5CBA5C, 0x6FD26F, 0x80E880, 0x90FC90,
  0x143C00, 0x355F18, 0x527E2D, 0x6E9C42,
  0x87B754, 0x9ED065, 0xB4E775, 0xC8FC84,
  0x303800, 0x505916, 0x6D762B, 0x88923E,
  0xA0AB4F, 0xB7C25F, 0xCCD86E, 0xE0EC7C,
  0x482C00, 0x694D14, 0x866A26, 0xA28638,
  0xBB9F47, 0xD2B656, 0xE8CC63, 0xFCE070,
};

static uint32_t
ntsc_color (int index)
{
  /* PAL alternates warm and cool hues; 0, 1, 14 and 15 are grey. */
  static const int pal_hue[16] = { 0, 0, 1, 14, 2, 13, 3, 12, 4, 11,
                                   5, 10, 6, 9, 0, 0 };
  int hue = index >> 3;

  if (pal)
    hue = pal_hue[hue];

  return 0xFF000000u | palette[hue * 8 + (index & 7)];
}

static uint32_t
pixel_color (Byte color)
{
  return color == 0 ? 0xFF000000u : ntsc_color (color);
}

void
tia_set_phosphor (bool enabled)
{
  phosphor = enabled;
}

void
tia_render_lines (uint32_t *pixels, int first, int count)
{
  for (int y = 0; y < count; y++)
    for (int x = 0; x < TIA_WIDTH; x++)
      {
        int line = first + y;
        Byte now = shown[line][x], last = older[0][line][x];
        uint32_t color = pixel_color (now);
        /* Keep the afterglow only where a pixel alternates with black, as in
           flickering sprites and interlaced logos. Blending more than that
           smears scrolling patterns. */
        if (phosphor && (color & 0xFFFFFF) == 0 && now != last
            && now == older[1][line][x] && last == older[2][line][x])
          color = pixel_color (last);
        pixels[y * TIA_WIDTH + x] = color;
      }
}

/* For the debugger: the frame being drawn over a dimmed previous one. */
void
tia_render_live (uint32_t *pixels, int first, int count)
{
  for (int y = 0; y < count; y++)
    for (int x = 0; x < TIA_WIDTH; x++)
      {
        int line = first + y;
        bool drawn = line < tia.line
                     || (line == tia.line && x + TIA_HBLANK < tia_column ());
        pixels[y * TIA_WIDTH + x]
            = drawn ? pixel_color (screen[line][x])
                    : 0xFF000000u
                          | ((pixel_color (shown[line][x]) >> 2) & 0x3F3F3F);
        if (line == tia.line && x + TIA_HBLANK == tia_column ())
          pixels[y * TIA_WIDTH + x] = 0xFFFFFFFFu; /* the beam */
      }
}

void
tia_render (uint32_t *pixels)
{
  tia_render_lines (pixels, TIA_FIRST_LINE, TIA_VISIBLE_LINES);
}

size_t
tia_audio (int16_t *out, size_t max)
{
  size_t count = sample_count < max ? sample_count : max;
  memcpy (out, samples, count * sizeof out[0]);
  sample_count = 0;
  return count;
}
