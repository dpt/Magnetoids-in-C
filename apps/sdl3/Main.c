/**
 * Main.c
 *
 * This file is part of "Magnetoids in C".
 *
 * The SDL3 host: a window for the display, the keyboard and mouse for
 * INKEY, and a 50 Hz clock for the vertical sync.
 *
 * Usage: magnetoids [--mute] [--cheat] [--level N] path/to/Proggy (the
 * demo) or path/to/Maincode (the full game)
 *
 * The original game was written by Frank Föhl, with music by Thomas Mohr,
 * and published by Oregan Developments in 1994.
 * The recreated version is copyright (c) 2026 David Thomas.
 */

#include <setjmp.h>
#include <stdio.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include "C99/Types.h"

#include "Magnetoids/Magnetoids.h"

/* ----------------------------------------------------------------------- */

/** The window is the screen at this scale. Mode 13's pixels are square. */
#define SCALE 2

/** A vertical sync every 20 ms: a 50 Hz display. */
#define FRAME_NS (20 * SDL_NS_PER_MS)

typedef struct host
{
  magstate_t      *game;
  SDL_Window      *window;
  SDL_Renderer    *renderer;
  SDL_Texture     *texture;
  SDL_AudioStream *audio;      /* NULL if there is no sound */
  int              audio_rate; /* the rate of the sound put in, Hz */
  Uint64           next_vsync; /* when the next vertical sync is due */
  u8               buffer[32]; /* the keyboard buffer */
  int              buffer_in;  /* where the next character goes */
  int              buffer_out; /* where the next character comes from */
  bool             swallow;    /* the capture click's buttons are held */
  jmp_buf         quit;       /* where vsync goes when the window closes */
}
host_t;

/* ----------------------------------------------------------------------- */

/**
 * RISC OS internal key numbers and the SDL keys for them.
 *
 * The game tests the keys in its control sets, the cursor keys, Space,
 * Return, Shift, F1, Escape, Page Up and Page Down. Mouse buttons 9 to 11
 * are handled apart.
 */
static const struct
{
  u8           key;
  SDL_Scancode scancode;
}
keymap[] =
{
  { 0, SDL_SCANCODE_LSHIFT },  /* Shift (either) */
  { 0, SDL_SCANCODE_RSHIFT },
  { 1, SDL_SCANCODE_LCTRL },   /* Ctrl (either) */
  { 1, SDL_SCANCODE_RCTRL },
  { 2, SDL_SCANCODE_LALT },    /* Alt (either) */
  { 2, SDL_SCANCODE_RALT },
  { 16, SDL_SCANCODE_Q },
  { 17, SDL_SCANCODE_3 },
  { 18, SDL_SCANCODE_4 },
  { 19, SDL_SCANCODE_5 },
  { 20, SDL_SCANCODE_F4 },
  { 21, SDL_SCANCODE_8 },
  { 22, SDL_SCANCODE_F7 },
  { 23, SDL_SCANCODE_MINUS },
  { 25, SDL_SCANCODE_LEFT },
  { 32, SDL_SCANCODE_F10 },    /* Print (F0) */
  { 33, SDL_SCANCODE_W },
  { 34, SDL_SCANCODE_E },
  { 35, SDL_SCANCODE_T },
  { 36, SDL_SCANCODE_7 },
  { 37, SDL_SCANCODE_I },
  { 38, SDL_SCANCODE_9 },
  { 39, SDL_SCANCODE_0 },
  { 41, SDL_SCANCODE_DOWN },
  { 47, SDL_SCANCODE_BACKSPACE },
  { 48, SDL_SCANCODE_1 },
  { 49, SDL_SCANCODE_2 },
  { 50, SDL_SCANCODE_D },
  { 51, SDL_SCANCODE_R },
  { 52, SDL_SCANCODE_6 },
  { 53, SDL_SCANCODE_U },
  { 54, SDL_SCANCODE_O },
  { 55, SDL_SCANCODE_P },
  { 56, SDL_SCANCODE_LEFTBRACKET },
  { 57, SDL_SCANCODE_UP },
  { 63, SDL_SCANCODE_PAGEUP },
  { 65, SDL_SCANCODE_A },
  { 66, SDL_SCANCODE_X },
  { 67, SDL_SCANCODE_F },
  { 68, SDL_SCANCODE_Y },
  { 69, SDL_SCANCODE_J },
  { 70, SDL_SCANCODE_K },
  { 73, SDL_SCANCODE_RETURN },
  { 78, SDL_SCANCODE_PAGEDOWN },
  { 79, SDL_SCANCODE_APOSTROPHE }, // ' is taken to be 79: see docs/code.md
  { 81, SDL_SCANCODE_S },
  { 82, SDL_SCANCODE_C },
  { 83, SDL_SCANCODE_G },
  { 84, SDL_SCANCODE_H },
  { 85, SDL_SCANCODE_N },
  { 86, SDL_SCANCODE_L },
  { 87, SDL_SCANCODE_SEMICOLON },
  { 88, SDL_SCANCODE_RIGHTBRACKET },
  { 96, SDL_SCANCODE_TAB },
  { 97, SDL_SCANCODE_Z },
  { 98, SDL_SCANCODE_SPACE },
  { 99, SDL_SCANCODE_V },
  { 100, SDL_SCANCODE_B },
  { 101, SDL_SCANCODE_M },
  { 102, SDL_SCANCODE_COMMA },
  { 103, SDL_SCANCODE_PERIOD },
  { 104, SDL_SCANCODE_SLASH },
  { 112, SDL_SCANCODE_ESCAPE },
  { 113, SDL_SCANCODE_F1 },
  { 114, SDL_SCANCODE_F2 },
  { 115, SDL_SCANCODE_F3 },
  { 116, SDL_SCANCODE_F5 },
  { 117, SDL_SCANCODE_F6 },
  { 118, SDL_SCANCODE_F8 },
  { 119, SDL_SCANCODE_F9 },
  { 121, SDL_SCANCODE_RIGHT },
};

static int key_pressed(void *opaque, int key)
{
  host_t              *host;
  const bool          *keys;
  SDL_MouseButtonFlags buttons;
  size_t               i;

  host = opaque;

  /* Mouse buttons: 9 Select, 10 Menu, 11 Adjust. They count only while
   * the mouse is captured, and not until the click that captured it has
   * been let go. */
  if (key >= 9 && key <= 11)
  {
    if (!SDL_GetWindowRelativeMouseMode(host->window))
      return 0;
    buttons = SDL_GetMouseState(NULL, NULL);
    if (host->swallow)
    {
      if (buttons != 0)
        return 0;
      host->swallow = false;
    }
    return (key == 9 && (buttons & SDL_BUTTON_LMASK)) ||
           (key == 10 && (buttons & SDL_BUTTON_MMASK)) ||
           (key == 11 && (buttons & SDL_BUTTON_RMASK));
  }

  keys = SDL_GetKeyboardState(NULL);
  for (i = 0; i < NELEMS(keymap); i++)
    if (keymap[i].key == key && keys[keymap[i].scancode])
      return 1;

  return 0;
}

/* ----------------------------------------------------------------------- */

/** Put a pressed key's character in the keyboard buffer, as RISC OS would:
 * Return 13, Backspace and Delete 127, and printable ASCII as it is. */
static void buffer_key(host_t *host, SDL_Keycode key)
{
  int next;

  if (key == SDLK_RETURN)
    key = 13;
  else if (key == SDLK_BACKSPACE || key == SDLK_DELETE)
    key = 127;
  else if (key < 32 || key > 126)
    return;
  next = (host->buffer_in + 1) % (int) sizeof(host->buffer);
  if (next == host->buffer_out)
    return; /* full */
  host->buffer[host->buffer_in] = (u8) key;
  host->buffer_in = next;
}

static int read_key(void *opaque)
{
  host_t *host;
  int     c;

  host = opaque;
  if (host->buffer_out == host->buffer_in)
    return -1;
  c = host->buffer[host->buffer_out];
  host->buffer_out = (host->buffer_out + 1) % (int) sizeof(host->buffer);
  return c;
}

/* ----------------------------------------------------------------------- */

/** Show the bank on show, deal with events and wait for the next 50 Hz
 * tick. */
static void vsync(void *opaque)
{
  host_t   *host;
  SDL_Event event;
  const u8 *display;
  void     *pixels;
  int       pitch;
  int       x;
  int       y;
  Uint64    now;

  host = opaque;

  while (SDL_PollEvent(&event))
  {
    if (event.type == SDL_EVENT_QUIT)
      longjmp(host->quit, 1);
    if (event.type == SDL_EVENT_KEY_DOWN)
      buffer_key(host, event.key.key);
    /* The game steers by mouse motion, so a click captures the mouse and
     * losing focus lets it go. */
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
        !SDL_GetWindowRelativeMouseMode(host->window))
    {
      SDL_SetWindowRelativeMouseMode(host->window, true);
      host->swallow = true;
    }
    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST)
      SDL_SetWindowRelativeMouseMode(host->window, false);
  }

  display = magnetoids_display(host->game);
  if (SDL_LockTexture(host->texture, NULL, &pixels, &pitch))
  {
    for (y = 0; y < MAGNETOIDS_HEIGHT; y++)
    {
      Uint32 *row;

      row = (Uint32 *) ((Uint8 *) pixels + y * pitch);
      for (x = 0; x < MAGNETOIDS_WIDTH; x++)
        row[x] = magnetoids_palette(display[y * MAGNETOIDS_WIDTH + x]);
    }
    SDL_UnlockTexture(host->texture);
  }
  SDL_RenderClear(host->renderer);
  SDL_RenderTexture(host->renderer, host->texture, NULL, NULL);
  SDL_RenderPresent(host->renderer);

  now = SDL_GetTicksNS();
  if (now < host->next_vsync)
    SDL_DelayNS(host->next_vsync - now);
  else
    host->next_vsync = now; /* fell behind: start again from now */
  host->next_vsync += FRAME_NS;
}

static u32 centiseconds(void *opaque)
{
  (void) opaque;
  return (u32) (SDL_GetTicks() / 10);
}

/** Relative mouse motion; SDL's y runs down, RISC OS's up. */
static void mouse_motion(void *opaque, int *dx, int *dy)
{
  host_t *host;
  float   x;
  float   y;

  host = opaque;
  SDL_GetRelativeMouseState(&x, &y);
  if (!SDL_GetWindowRelativeMouseMode(host->window))
    x = y = 0; /* not captured: the pointer is the user's */
  *dx = (int) x;
  *dy = (int) -y;
}

/** Queue the game's sound. SDL converts it to the device's rate. */
static void sound_play(void      *opaque,
                       const s16 *samples,
                       int        frames,
                       int        rate_hz)
{
  host_t       *host;
  SDL_AudioSpec spec;

  host = opaque;
  if (rate_hz != host->audio_rate)
  {
    spec.format   = SDL_AUDIO_S16;
    spec.channels = 2;
    spec.freq     = rate_hz;
    SDL_SetAudioStreamFormat(host->audio, &spec, NULL);
    host->audio_rate = rate_hz;
  }
  SDL_PutAudioStreamData(host->audio, samples, frames * 4);
}

static int sound_queued(void *opaque)
{
  host_t *host;

  host = opaque;
  return SDL_GetAudioStreamQueued(host->audio) / 4;
}

/* ----------------------------------------------------------------------- */

int main(int argc, char *argv[])
{
  int               mute;
  int               cheat;
  long              level;
  int               i;
  char             *end;
  const char       *path;
  host_t            host;
  magnetoids_host_t services;
  int               rc;
  SDL_AudioSpec     spec;

  mute  = 0;
  cheat = 0;
  level = 1;
  for (i = 1; i < argc - 1; i++)
  {
    if (SDL_strcmp(argv[i], "--mute") == 0)
    {
      mute = 1;
    }
    else if (SDL_strcmp(argv[i], "--cheat") == 0)
    {
      cheat = 1;
    }
    else if (SDL_strcmp(argv[i], "--level") == 0 && i + 1 < argc - 1)
    {
      level = SDL_strtol(argv[i + 1], &end, 10);
      if (end == argv[i + 1] || *end != '\0')
        break;
      i++;
    }
    else
    {
      break;
    }
  }
  if (i != argc - 1 || SDL_strncmp(argv[i], "--", 2) == 0)
  {
    fprintf(stderr,
            "Usage: %s [--mute] [--cheat] [--level N] path/to/Proggy "
            "or path/to/Maincode\n",
            argv[0]);
    return 1;
  }
  path = argv[i];

  SDL_zero(host);
  rc = 1;

  if (!SDL_Init(SDL_INIT_VIDEO))
  {
    fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
    return 1;
  }

  if (!SDL_CreateWindowAndRenderer("Magnetoids",
                                   MAGNETOIDS_WIDTH * SCALE,
                                   MAGNETOIDS_HEIGHT * SCALE,
                                   SDL_WINDOW_RESIZABLE,
                                   &host.window,
                                   &host.renderer))
  {
    fprintf(stderr, "SDL_CreateWindowAndRenderer: %s\n", SDL_GetError());
    goto exit;
  }
  SDL_SetRenderLogicalPresentation(host.renderer,
                                   MAGNETOIDS_WIDTH,
                                   MAGNETOIDS_HEIGHT,
                                   SDL_LOGICAL_PRESENTATION_LETTERBOX);
  SDL_SetRenderVSync(host.renderer, 0);

  host.texture = SDL_CreateTexture(host.renderer,
                                   SDL_PIXELFORMAT_XRGB8888,
                                   SDL_TEXTUREACCESS_STREAMING,
                                   MAGNETOIDS_WIDTH,
                                   MAGNETOIDS_HEIGHT);
  if (host.texture == NULL)
  {
    fprintf(stderr, "SDL_CreateTexture: %s\n", SDL_GetError());
    goto exit;
  }
  SDL_SetTextureScaleMode(host.texture, SDL_SCALEMODE_NEAREST);

  services.opaque       = &host;
  services.vsync        = vsync;
  services.key_pressed  = key_pressed;
  services.read_key     = read_key;
  services.centiseconds = centiseconds;
  services.mouse_motion = mouse_motion;
  services.sound_play   = NULL;
  services.sound_queued = NULL;

  /* Sound is optional: muted or without a device the game plays silent. */
  spec.format   = SDL_AUDIO_S16;
  spec.channels = 2;
  spec.freq     = 41667; /* the title's rate; the game changes it */
  if (!mute && SDL_InitSubSystem(SDL_INIT_AUDIO))
    host.audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
                                           &spec,
                                           NULL,
                                           NULL);
  if (host.audio != NULL)
  {
    host.audio_rate       = spec.freq;
    services.sound_play   = sound_play;
    services.sound_queued = sound_queued;
    SDL_ResumeAudioStreamDevice(host.audio);
  }
  else if (!mute)
  {
    fprintf(stderr, "No sound: %s\n", SDL_GetError());
  }

  host.game = magnetoids_create(path, &services);
  if (host.game == NULL)
    goto exit;
  if (cheat && !magnetoids_cheat(host.game))
    fprintf(stderr, "No cheat: the demo does not have one\n");
  if (!magnetoids_start_level(host.game, level))
  {
    fprintf(stderr,
            "Bad level %ld: the demo has 1 to 3, the full game 1 to 999\n",
            level);
    goto exit;
  }

  host.next_vsync = SDL_GetTicksNS();
  if (setjmp(host.quit) == 0)
    magnetoids_run(host.game);
  rc = 0;

exit:
  magnetoids_destroy(host.game);
  SDL_DestroyAudioStream(host.audio);
  SDL_DestroyTexture(host.texture);
  SDL_DestroyRenderer(host.renderer);
  SDL_DestroyWindow(host.window);
  SDL_Quit();
  return rc;
}
