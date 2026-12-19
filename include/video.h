#ifndef VIDEO_H
#define VIDEO_H

#include "config.h"

/*
   Text-mode video: a 16x16 grid of ASCII cells mapped at VRAM_BASE,
   drawn in an SDL2 window. Cell address = VRAM_BASE + y * 16 + x.
*/

#define VRAM_BASE 0xD100
#define VIDEO_COLS 16
#define VIDEO_ROWS 16

extern Byte video_ram[VIDEO_COLS * VIDEO_ROWS];

bool video_init (void);
/* Handle window events and redraw. Returns false when the user quits. */
bool video_update (void);
void video_shutdown (void);

#endif /* VIDEO_H */
