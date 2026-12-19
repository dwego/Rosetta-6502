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
  Voice voice[2];
} tia;

static Byte screen[TIA_MAX_LINES][TIA_WIDTH];
static Byte shown[TIA_MAX_LINES][TIA_WIDTH];
static int16_t samples[2 * TIA_MAX_LINES * 2];
static size_t sample_count;

void
tia_reset (void)
{
  memset (&tia, 0, sizeof tia);
  memset (screen, 0, sizeof screen);
  memset (shown, 0, sizeof shown);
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
  bool pf = playfield_pixel (x);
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
  memcpy (shown, screen, sizeof shown);
  memset (screen, 0, sizeof screen);
  tia.line = 0;
  tia.frame_done = true;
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

      if (x >= 0 && !(tia.reg[VBLANK] & 2) && !(tia.comb && x < 8))
        draw_pixel (x);

      if (column == TIA_LINE_CLOCKS - 1)
        {
          tia.comb = false;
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

  if (x < 0)
    tia.position[object] = player ? 3 : 2;
  else
    tia.position[object] = (x + (player ? 5 : 4)) % TIA_WIDTH;
}

void
tia_write (Byte reg, Byte data)
{
  reg &= 0x3F;
  Byte previous = tia.reg[reg];
  tia.reg[reg] = data;

  switch (reg)
    {
    case VSYNC:
      if ((data & 2) && !(previous & 2))
        end_frame ();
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
      for (int object = 0; object < OBJECTS; object++)
        {
          int motion = tia.reg[HMP0 + object] >> 4;
          if (motion > 7)
            motion -= 16;
          tia.position[object]
              = (tia.position[object] - motion + TIA_WIDTH) % TIA_WIDTH;
        }
      if (tia.clock % TIA_LINE_CLOCKS < TIA_HBLANK)
        tia.comb = true;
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

  if (reg == 0x0C)
    return (tia.fire ? 0 : 0x80) | low;
  if (reg == 0x0D)
    return 0x80 | low;

  return low;
}

void
tia_set_fire (bool pressed)
{
  tia.fire = pressed;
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

/* Approximation of the NTSC palette from hue and luminance. */
static uint32_t
ntsc_color (int index)
{
  /* Unit vectors (U, V) x1000 for hues 1-15. */
  static const int hue[15][2] = {
    { -985, 174 }, { -766, 643 }, { -342, 940 }, { 174, 985 }, { 643, 766 },
    { 940, 342 },  { 996, -87 },  { 819, -574 }, { 423, -906 }, { -87, -996 },
    { -574, -819 }, { -906, -423 }, { -999, 35 }, { -866, 500 }, { -500, 866 },
  };
  int h = index >> 3;
  int y = 16 + (index & 7) * 32;
  int u = 0, v = 0;

  if (h > 0)
    {
      u = hue[h - 1][0] * 70 / 1000;
      v = hue[h - 1][1] * 70 / 1000;
    }

  int r = y + v * 114 / 100;
  int g = y - u * 39 / 100 - v * 58 / 100;
  int b = y + u * 203 / 100;

#define CLAMP(c) ((uint32_t)((c) < 0 ? 0 : (c) > 255 ? 255 : (c)))
  return 0xFF000000u | CLAMP (r) << 16 | CLAMP (g) << 8 | CLAMP (b);
}

void
tia_render (uint32_t *pixels)
{
  for (int y = 0; y < TIA_VISIBLE_LINES; y++)
    for (int x = 0; x < TIA_WIDTH; x++)
      {
        Byte color = shown[TIA_FIRST_LINE + y][x];
        pixels[y * TIA_WIDTH + x]
            = color == 0 ? 0xFF000000u : ntsc_color (color);
      }
}

size_t
tia_audio (int16_t *out, size_t max)
{
  size_t count = sample_count < max ? sample_count : max;
  memcpy (out, samples, count * sizeof out[0]);
  sample_count = 0;
  return count;
}
