#ifndef VIDEO_H
#define VIDEO_H

#include "config.h"
#include "machine.h"

/*
   Graphics hardware and the SDL window that shows it.
   The register-level description is in docs/hardware.md.
*/

/* Legacy text mode: 16x16 ASCII cells. */
#define VRAM_BASE 0xD100
#define VIDEO_COLS 16
#define VIDEO_ROWS 16

/* Tile mode. */
#define SPRITE_BASE 0xD200
#define SPRITE_COUNT 64
#define TILEMAP_BASE 0xD400
#define COLORMAP_BASE 0xD800
#define GFX_END 0xDBFF
#define MAP_COLS 32
#define MAP_ROWS 30
#define CHARSET_BASE 0xC800
#define CHARSET_SIZE 2048

#define SCREEN_WIDTH 256
#define SCREEN_HEIGHT 240

extern Byte video_ram[VIDEO_COLS * VIDEO_ROWS];
extern Byte gfx_ram[GFX_END - SPRITE_BASE + 1];

/* Copy the built-in font into an all-zero charset area. */
void ppu_install_font (Byte *charset);

/* Draw one frame as SCREEN_WIDTH x SCREEN_HEIGHT ARGB pixels. */
void ppu_render (const Byte *charset, bool tile_mode, uint32_t *pixels);

/* A second window living beside the game window, such as the monitor. */
typedef struct
{
  /* event: an SDL_Event. True when it belonged to that window. */
  bool (*event) (const void *event);
  /* True while it has the keyboard, so typing does not move the joystick. */
  bool (*has_focus) (void);
  /* Called once per displayed frame. */
  void (*frame) (void);
} VideoCompanion;

/* NULL removes it. */
void video_set_companion (const VideoCompanion *companion);

bool video_init (const Machine *machine);
/* Feed input and sound and redraw. Returns false when the user quits. */
bool video_update (const Machine *machine);
void video_shutdown (void);

#endif /* VIDEO_H */
