#include "video.h"

#include "console.h"
#include "keyboard.h"

#include <SDL.h>

#define SCALE 3

static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_Texture *texture;
static SDL_AudioDeviceID audio;
static const VideoCompanion *companion;

void
video_set_companion (const VideoCompanion *new_companion)
{
  companion = new_companion;
}

bool
video_init (const Machine *machine)
{
  if (SDL_Init (SDL_INIT_VIDEO) != 0)
    {
      fprintf (stderr, "SDL_Init failed: %s\n", SDL_GetError ());
      return false;
    }

  window = SDL_CreateWindow (machine->title, SDL_WINDOWPOS_CENTERED,
                             SDL_WINDOWPOS_CENTERED, machine->display_width * SCALE,
                             machine->display_height * SCALE, SDL_WINDOW_RESIZABLE);
  if (window != NULL)
    renderer = SDL_CreateRenderer (window, -1, 0);
  if (renderer != NULL)
    {
      SDL_RenderSetLogicalSize (renderer, machine->display_width,
                                machine->display_height);
      texture = SDL_CreateTexture (renderer, SDL_PIXELFORMAT_ARGB8888,
                                   SDL_TEXTUREACCESS_STREAMING,
                                   machine->width, machine->height);
    }

  if (texture == NULL)
    {
      fprintf (stderr, "SDL window failed: %s\n", SDL_GetError ());
      video_shutdown ();
      return false;
    }

  /* Sound is optional: carry on without it. */
  SDL_AudioSpec want = { .freq = machine->sample_rate, .format = AUDIO_S16SYS,
                         .channels = 1, .samples = 512 };
  if (SDL_InitSubSystem (SDL_INIT_AUDIO) == 0)
    audio = SDL_OpenAudioDevice (NULL, 0, &want, NULL, 0);
  if (audio != 0)
    SDL_PauseAudioDevice (audio, 0);

  keyboard_use_queue ();
  SDL_StartTextInput ();
  return true;
}

static void
read_input (const Machine *machine, Input *input)
{
  const Uint8 *keys = SDL_GetKeyboardState (NULL);
  Byte *pad = &input->pad[0];

  pad[0] = pad[1] = 0;

  if (keys[SDL_SCANCODE_UP] || keys[SDL_SCANCODE_W])
    pad[0] |= PAD_UP;
  if (keys[SDL_SCANCODE_DOWN] || keys[SDL_SCANCODE_S])
    pad[0] |= PAD_DOWN;
  if (keys[SDL_SCANCODE_LEFT] || keys[SDL_SCANCODE_A])
    pad[0] |= PAD_LEFT;
  if (keys[SDL_SCANCODE_RIGHT] || keys[SDL_SCANCODE_D])
    pad[0] |= PAD_RIGHT;
  if (keys[SDL_SCANCODE_Z] || keys[SDL_SCANCODE_SPACE])
    pad[0] |= PAD_A;
  if (keys[SDL_SCANCODE_X])
    pad[0] |= PAD_B;
  if (keys[SDL_SCANCODE_RETURN])
    pad[0] |= PAD_START;
  if (keys[SDL_SCANCODE_RSHIFT])
    pad[0] |= PAD_SELECT;

  /* Second player. */
  if (keys[SDL_SCANCODE_I])
    pad[1] |= PAD_UP;
  if (keys[SDL_SCANCODE_K])
    pad[1] |= PAD_DOWN;
  if (keys[SDL_SCANCODE_J])
    pad[1] |= PAD_LEFT;
  if (keys[SDL_SCANCODE_L])
    pad[1] |= PAD_RIGHT;
  if (keys[SDL_SCANCODE_U])
    pad[1] |= PAD_A;

  /* The mouse is the paddle. */
  int x = 0, width = 1, height = 1;
  Uint32 buttons = SDL_GetMouseState (&x, NULL);
  SDL_GetWindowSize (window, &width, &height);
  int position = x * 255 / (width > 1 ? width - 1 : 1);
  input->paddle = (Byte)(position < 0 ? 0 : position > 255 ? 255 : position);
  input->paddle_button = (buttons & SDL_BUTTON (SDL_BUTTON_LEFT)) != 0;

  (void)machine;
}

bool
video_update (const Machine *machine)
{
  static uint32_t pixels[MAX_FRAME_WIDTH * MAX_FRAME_HEIGHT];
  static int16_t samples[MAX_FRAME_SAMPLES];
  static Input input;
  SDL_Event event;

  while (SDL_PollEvent (&event))
    {
      if (event.type == SDL_QUIT)
        return false;

      if (companion != NULL)
        {
          if (companion->event (&event))
            continue;
          /* With two windows, closing one does not send SDL_QUIT. Only this
             window ends the game: SDL also reports the other one closing
             after it is gone. */
          if (event.type == SDL_WINDOWEVENT
              && event.window.event == SDL_WINDOWEVENT_CLOSE
              && event.window.windowID == SDL_GetWindowID (window))
            return false;
        }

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

          /* Console switches and debugger keys. */
          SDL_Keycode key = event.key.keysym.sym;
          if (!event.key.repeat && (key == SDLK_1 || key == SDLK_2))
            input.hard[key - SDLK_1] = !input.hard[key - SDLK_1];
          if (!event.key.repeat && key == SDLK_3)
            input.black_white = !input.black_white;
          if (machine->command != NULL && key < 128
              && strchr ("pfgbtr", (char)key) != NULL && key != 0)
            machine->command ((char)key);
        }
    }

  read_input (machine, &input);
  if (companion != NULL && companion->has_focus ())
    {
      input.pad[0] = input.pad[1] = 0;
      input.paddle_button = false;
    }
  machine->set_input (&input);

  size_t count = machine->audio (samples, MAX_FRAME_SAMPLES);
  /* Drop sound rather than let it lag behind the picture. */
  if (audio != 0
      && SDL_GetQueuedAudioSize (audio) < (Uint32)machine->sample_rate / 4)
    SDL_QueueAudio (audio, samples, (Uint32)(count * sizeof samples[0]));

  machine->render (pixels);
  SDL_UpdateTexture (texture, NULL, pixels,
                     machine->width * (int)sizeof pixels[0]);
  SDL_RenderClear (renderer);
  SDL_RenderCopy (renderer, texture, NULL, NULL);
  SDL_RenderPresent (renderer);
  if (companion != NULL)
    companion->frame ();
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
