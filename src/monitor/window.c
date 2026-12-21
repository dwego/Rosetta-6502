/* The monitor's SDL window: events in, the drawing of ui.c out. */
#include "monitor_window.h"

#include "video.h"

#include <SDL.h>

/* Redraw every third video frame: enough to read, cheap to run. */
#define REDRAW_EVERY 3

static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_Texture *texture;
static Monitor *monitor;
static const Machine *machine;
static MonitorTab tab;
static int scroll, limit;
static unsigned frames;

static void
destroy (void)
{
  if (texture != NULL)
    SDL_DestroyTexture (texture);
  if (renderer != NULL)
    SDL_DestroyRenderer (renderer);
  if (window != NULL)
    SDL_DestroyWindow (window);

  texture = NULL;
  renderer = NULL;
  window = NULL;
}

static void
show_tab (int next)
{
  tab = (MonitorTab)((next + TAB_COUNT) % TAB_COUNT);
  scroll = 0;
}

/* The ROM tab: which bank to look at. The cartridge is not touched. */
static void
show_bank (int bank)
{
  int banks = (int)monitor->analysis.layout.banks;

  monitor->rom_bank = banks > 0 && bank >= 0 ? bank % banks : -1;
  scroll = 0;
}

static void
scroll_by (int rows)
{
  scroll += rows;
  scroll = scroll < 0 ? 0 : scroll > limit ? limit : scroll;
}

/* Execution keys are passed to the machine's own debugger. */
static void
key_down (const SDL_KeyboardEvent *event)
{
  SDL_Keycode key = event->keysym.sym;

  if (key == SDLK_SPACE)
    key = SDLK_p;

  if (key > 0 && key < 128 && strchr ("pfgbtr", (char)key) != NULL)
    {
      if (machine->command != NULL)
        machine->command ((char)key);
    }
  else if (tab == TAB_ROM && (key == SDLK_LEFTBRACKET || key == SDLK_COMMA))
    show_bank ((int)monitor_rom_bank (monitor)
               + (int)monitor->analysis.layout.banks - 1);
  else if (tab == TAB_ROM
           && (key == SDLK_RIGHTBRACKET || key == SDLK_PERIOD))
    show_bank ((int)monitor_rom_bank (monitor) + 1);
  else if (tab == TAB_ROM && key == SDLK_a)
    show_bank (-1);
  else if (tab == TAB_ROM && key == SDLK_v)
    {
      monitor->rom_source = !monitor->rom_source;
      scroll = 0;
    }
  else if (key >= SDLK_1 && key < SDLK_1 + TAB_COUNT)
    show_tab ((int)(key - SDLK_1));
  else if (key == SDLK_TAB || key == SDLK_RIGHT)
    show_tab ((int)tab + (event->keysym.mod & KMOD_SHIFT ? -1 : 1));
  else if (key == SDLK_LEFT)
    show_tab ((int)tab - 1);
  else if (key == SDLK_UP)
    scroll_by (-1);
  else if (key == SDLK_DOWN)
    scroll_by (1);
  else if (key == SDLK_PAGEUP)
    scroll_by (-15);
  else if (key == SDLK_PAGEDOWN)
    scroll_by (15);
}

static bool
handle_event (const void *data)
{
  const SDL_Event *event = data;
  Uint32 id = window != NULL ? SDL_GetWindowID (window) : 0;

  if (window == NULL)
    return false;

  switch (event->type)
    {
    case SDL_WINDOWEVENT:
      if (event->window.windowID != id)
        return false;
      /* Closing the monitor leaves the game running. */
      if (event->window.event == SDL_WINDOWEVENT_CLOSE)
        destroy ();
      return true;
    case SDL_KEYDOWN:
      if (event->key.windowID != id)
        return false;
      key_down (&event->key);
      return true;
    case SDL_KEYUP:
      return event->key.windowID == id;
    case SDL_TEXTINPUT:
      return event->text.windowID == id;
    case SDL_MOUSEBUTTONDOWN:
      if (event->button.windowID != id)
        return false;
      {
        /* The logical size has already mapped the coordinates. */
        int clicked = monitor_tab_at (event->button.x, event->button.y);
        if (clicked >= 0)
          show_tab (clicked);
        else if (tab == TAB_ROM)
          {
            int bank = monitor_bank_at (monitor, event->button.x,
                                        event->button.y);
            if (bank >= 0)
              show_bank (bank);
          }
      }
      return true;
    case SDL_MOUSEWHEEL:
      if (event->wheel.windowID != id)
        return false;
      scroll_by (-event->wheel.y * 3);
      return true;
    default:
      return false;
    }
}

static bool
has_focus (void)
{
  return window != NULL && SDL_GetKeyboardFocus () == window;
}

static void
frame (void)
{
  static uint32_t pixels[MONITOR_WIDTH * MONITOR_HEIGHT];

  /* Keep following rebuilds even after the window was closed. */
  if (++frames % 30 == 0)
    monitor_check_listing (monitor);

  if (window == NULL || frames % REDRAW_EVERY != 0)
    return;

  limit = monitor_draw (monitor, tab, scroll, pixels);
  SDL_UpdateTexture (texture, NULL, pixels,
                     MONITOR_WIDTH * (int)sizeof pixels[0]);
  SDL_RenderClear (renderer);
  SDL_RenderCopy (renderer, texture, NULL, NULL);
  SDL_RenderPresent (renderer);
}

static const VideoCompanion companion
    = { .event = handle_event, .has_focus = has_focus, .frame = frame };

bool
monitor_window_open (Monitor *new_monitor, const Machine *new_machine)
{
  monitor = new_monitor;
  machine = new_machine;

  window = SDL_CreateWindow ("Rosetta monitor", 20, 60, MONITOR_WIDTH * 2,
                             MONITOR_HEIGHT * 2,
                             SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
  if (window != NULL)
    renderer = SDL_CreateRenderer (window, -1, 0);
  if (renderer != NULL)
    {
      SDL_RenderSetLogicalSize (renderer, MONITOR_WIDTH, MONITOR_HEIGHT);
      texture = SDL_CreateTexture (renderer, SDL_PIXELFORMAT_ARGB8888,
                                   SDL_TEXTUREACCESS_STREAMING, MONITOR_WIDTH,
                                   MONITOR_HEIGHT);
    }

  if (texture == NULL)
    {
      fprintf (stderr, "Monitor window failed: %s\n", SDL_GetError ());
      destroy ();
      return false;
    }

  video_set_companion (&companion);
  return true;
}

void
monitor_window_close (void)
{
  video_set_companion (NULL);
  destroy ();
}
