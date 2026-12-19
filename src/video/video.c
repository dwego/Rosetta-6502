#include "video.h"

#include "font5x7.h"
#include "keyboard.h"

#include <SDL.h>

#define SCALE 4
#define CELL_W (6 * SCALE)
#define CELL_H (8 * SCALE)

static SDL_Window *window;
static SDL_Renderer *renderer;

bool
video_init (void)
{
  if (SDL_Init (SDL_INIT_VIDEO) != 0)
    {
      fprintf (stderr, "SDL_Init failed: %s\n", SDL_GetError ());
      return false;
    }

  window = SDL_CreateWindow ("Rosetta-6502", SDL_WINDOWPOS_CENTERED,
                             SDL_WINDOWPOS_CENTERED, VIDEO_COLS * CELL_W,
                             VIDEO_ROWS * CELL_H, 0);
  if (window != NULL)
    renderer = SDL_CreateRenderer (window, -1, 0);

  if (renderer == NULL)
    {
      fprintf (stderr, "SDL window failed: %s\n", SDL_GetError ());
      video_shutdown ();
      return false;
    }

  keyboard_use_queue ();
  SDL_StartTextInput ();
  return true;
}

static void
draw_cell (int column, int row, Byte character)
{
  if (character < 0x20 || character > 0x7E)
    return;

  const unsigned char *glyph = font5x7[character - 0x20];

  for (int x = 0; x < 5; x++)
    for (int y = 0; y < 7; y++)
      if (glyph[x] & (1 << y))
        {
          SDL_Rect pixel = { column * CELL_W + x * SCALE,
                             row * CELL_H + y * SCALE, SCALE, SCALE };
          SDL_RenderFillRect (renderer, &pixel);
        }
}

bool
video_update (void)
{
  SDL_Event event;

  while (SDL_PollEvent (&event))
    {
      if (event.type == SDL_QUIT)
        return false;

      if (event.type == SDL_TEXTINPUT)
        {
          unsigned char key = (unsigned char)event.text.text[0];
          if (key < 0x80)
            keyboard_push (key);
        }
      else if (event.type == SDL_KEYDOWN)
        {
          switch (event.key.keysym.sym)
            {
            case SDLK_ESCAPE:
              return false;
            case SDLK_RETURN:
              keyboard_push ('\n');
              break;
            case SDLK_BACKSPACE:
              keyboard_push ('\b');
              break;
            default:
              break;
            }
        }
    }

  SDL_SetRenderDrawColor (renderer, 0, 0, 0, 255);
  SDL_RenderClear (renderer);
  SDL_SetRenderDrawColor (renderer, 80, 255, 120, 255);

  for (int row = 0; row < VIDEO_ROWS; row++)
    for (int column = 0; column < VIDEO_COLS; column++)
      draw_cell (column, row, video_ram[row * VIDEO_COLS + column]);

  SDL_RenderPresent (renderer);
  return true;
}

void
video_shutdown (void)
{
  if (renderer != NULL)
    SDL_DestroyRenderer (renderer);
  if (window != NULL)
    SDL_DestroyWindow (window);

  renderer = NULL;
  window = NULL;
  SDL_Quit ();
}
