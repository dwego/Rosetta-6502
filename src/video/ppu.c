#include "video.h"

#include "font5x7.h"

Byte video_ram[VIDEO_COLS * VIDEO_ROWS];
Byte gfx_ram[GFX_END - SPRITE_BASE + 1];

#define GFX(address) gfx_ram[(address) - SPRITE_BASE]

static const uint32_t palette[16] = {
  0xFF000000, 0xFFFFFFFF, 0xFFE03C32, 0xFF50E070, 0xFF3C64E0, 0xFFFFE040,
  0xFF40D8E8, 0xFFD850D8, 0xFFFF9030, 0xFF8C5A2C, 0xFFFF90A0, 0xFF404040,
  0xFF808080, 0xFFC0C0C0, 0xFF207838, 0xFF182060,
};

void
ppu_install_font (Byte *charset)
{
  for (int i = 0; i < CHARSET_SIZE; i++)
    if (charset[i] != 0)
      return; /* the firmware brought its own graphics */

  for (int character = 0x21; character <= 0x7E; character++)
    for (int x = 0; x < 5; x++)
      for (int y = 0; y < 7; y++)
        if (font5x7[character - 0x20][x] & (1 << y))
          charset[character * 8 + y] |= (Byte)(0x80 >> (x + 1));
}

/* The legacy 16x16 screen is centred, each font pixel doubled. */
static void
render_text (uint32_t *pixels)
{
  const int left = (SCREEN_WIDTH - VIDEO_COLS * 12) / 2;
  const int top = (SCREEN_HEIGHT - VIDEO_ROWS * 15) / 2;

  for (int cell = 0; cell < VIDEO_COLS * VIDEO_ROWS; cell++)
    {
      Byte character = video_ram[cell];
      if (character < 0x20 || character > 0x7E)
        continue;

      for (int x = 0; x < 10; x++)
        for (int y = 0; y < 14; y++)
          if (font5x7[character - 0x20][x / 2] & (1 << (y / 2)))
            pixels[(top + cell / VIDEO_COLS * 15 + y) * SCREEN_WIDTH + left
                   + cell % VIDEO_COLS * 12 + x]
                = palette[3];
    }
}

static void
render_tiles (const Byte *charset, uint32_t *pixels)
{
  for (int cell = 0; cell < MAP_COLS * MAP_ROWS; cell++)
    {
      const Byte *tile = &charset[GFX (TILEMAP_BASE + cell) * 8];
      Byte color = GFX (COLORMAP_BASE + cell);
      uint32_t ink = palette[color & 0x0F];
      uint32_t paper = palette[color >> 4];

      /* A colour byte of 0 means "not set": white on black. */
      if (color == 0)
        ink = palette[1];

      for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++)
          pixels[(cell / MAP_COLS * 8 + y) * SCREEN_WIDTH + cell % MAP_COLS * 8
                 + x]
              = tile[y] & (0x80 >> x) ? ink : paper;
    }

  /* Sprite 0 is drawn last, so it is on top. */
  for (int index = SPRITE_COUNT - 1; index >= 0; index--)
    {
      const Byte *sprite = &GFX (SPRITE_BASE + index * 4);
      int top = sprite[0];
      const Byte *tile = &charset[sprite[1] * 8];
      Byte attributes = sprite[2];
      int left = sprite[3];

      if (!(attributes & 0x80))
        continue;

      for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++)
          {
            int source_x = attributes & 0x20 ? 7 - x : x;
            int source_y = attributes & 0x40 ? 7 - y : y;

            if ((tile[source_y] & (0x80 >> source_x))
                && left + x < SCREEN_WIDTH && top + y < SCREEN_HEIGHT)
              pixels[(top + y) * SCREEN_WIDTH + left + x]
                  = palette[attributes & 0x0F];
          }
    }
}

void
ppu_render (const Byte *charset, bool tile_mode, uint32_t *pixels)
{
  for (int i = 0; i < SCREEN_WIDTH * SCREEN_HEIGHT; i++)
    pixels[i] = palette[0];

  if (tile_mode)
    render_tiles (charset, pixels);
  else
    render_text (pixels);
}
