#include "video.h"

#include "console.h"
#include "keyboard.h"

#include <SDL.h>

#define SCALE 3
#define SAMPLE_RATE 44100

static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_Texture *texture;
static SDL_AudioDeviceID audio;
static SDL_atomic_t tone_hz;

/* Square wave generator, runs on SDL's audio thread. */
static void
audio_callback (void *userdata, Uint8 *stream, int length)
{
  static unsigned phase = 0;
  Sint16 *samples = (Sint16 *)stream;
  unsigned frequency = (unsigned)SDL_AtomicGet (&tone_hz);
  (void)userdata;

  for (int i = 0; i < length / 2; i++)
    {
      phase = (phase + frequency) % SAMPLE_RATE;
      samples[i] = frequency == 0 ? 0 : phase < SAMPLE_RATE / 2 ? 3000 : -3000;
    }
}

bool
video_init (void)
{
  if (SDL_Init (SDL_INIT_VIDEO) != 0)
    {
      fprintf (stderr, "SDL_Init failed: %s\n", SDL_GetError ());
      return false;
    }

  window = SDL_CreateWindow ("Rosetta-6502", SDL_WINDOWPOS_CENTERED,
                             SDL_WINDOWPOS_CENTERED, SCREEN_WIDTH * SCALE,
                             SCREEN_HEIGHT * SCALE, SDL_WINDOW_RESIZABLE);
  if (window != NULL)
    renderer = SDL_CreateRenderer (window, -1, 0);
  if (renderer != NULL)
    {
      SDL_RenderSetLogicalSize (renderer, SCREEN_WIDTH, SCREEN_HEIGHT);
      texture = SDL_CreateTexture (renderer, SDL_PIXELFORMAT_ARGB8888,
                                   SDL_TEXTUREACCESS_STREAMING, SCREEN_WIDTH,
                                   SCREEN_HEIGHT);
    }

  if (texture == NULL)
    {
      fprintf (stderr, "SDL window failed: %s\n", SDL_GetError ());
      video_shutdown ();
      return false;
    }

  /* Sound is optional: carry on without it. */
  SDL_AudioSpec want = { .freq = SAMPLE_RATE, .format = AUDIO_S16SYS,
                         .channels = 1, .samples = 512,
                         .callback = audio_callback };
  if (SDL_InitSubSystem (SDL_INIT_AUDIO) == 0)
    audio = SDL_OpenAudioDevice (NULL, 0, &want, NULL, 0);
  if (audio != 0)
    SDL_PauseAudioDevice (audio, 0);

  keyboard_use_queue ();
  SDL_StartTextInput ();
  return true;
}

static Byte
read_pad (void)
{
  const Uint8 *keys = SDL_GetKeyboardState (NULL);
  Byte pad = 0;

  if (keys[SDL_SCANCODE_UP] || keys[SDL_SCANCODE_W])
    pad |= PAD_UP;
  if (keys[SDL_SCANCODE_DOWN] || keys[SDL_SCANCODE_S])
    pad |= PAD_DOWN;
  if (keys[SDL_SCANCODE_LEFT] || keys[SDL_SCANCODE_A])
    pad |= PAD_LEFT;
  if (keys[SDL_SCANCODE_RIGHT] || keys[SDL_SCANCODE_D])
    pad |= PAD_RIGHT;
  if (keys[SDL_SCANCODE_Z] || keys[SDL_SCANCODE_SPACE])
    pad |= PAD_A;
  if (keys[SDL_SCANCODE_X])
    pad |= PAD_B;
  if (keys[SDL_SCANCODE_RETURN])
    pad |= PAD_START;
  if (keys[SDL_SCANCODE_RSHIFT])
    pad |= PAD_SELECT;

  return pad;
}

bool
video_update (const Byte *charset, bool tile_mode)
{
  static uint32_t pixels[SCREEN_WIDTH * SCREEN_HEIGHT];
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
          if (event.key.keysym.sym == SDLK_ESCAPE)
            return false;
          if (event.key.keysym.sym == SDLK_RETURN)
            keyboard_push ('\n');
          if (event.key.keysym.sym == SDLK_BACKSPACE)
            keyboard_push ('\b');
        }
    }

  console.pad = read_pad ();
  SDL_AtomicSet (&tone_hz, (int)console_tone ());

  ppu_render (charset, tile_mode, pixels);
  SDL_UpdateTexture (texture, NULL, pixels, SCREEN_WIDTH * sizeof pixels[0]);
  SDL_RenderClear (renderer);
  SDL_RenderCopy (renderer, texture, NULL, NULL);
  SDL_RenderPresent (renderer);
  return true;
}

void
video_shutdown (void)
{
  if (audio != 0)
    SDL_CloseAudioDevice (audio);
  if (texture != NULL)
    SDL_DestroyTexture (texture);
  if (renderer != NULL)
    SDL_DestroyRenderer (renderer);
  if (window != NULL)
    SDL_DestroyWindow (window);

  audio = 0;
  texture = NULL;
  renderer = NULL;
  window = NULL;
  SDL_Quit ();
}
