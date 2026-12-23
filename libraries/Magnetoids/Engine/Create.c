/**
 * Create.c
 *
 * This file is part of "Magnetoids in C".
 *
 * Creating and destroying the game.
 *
 * The original game was written by Frank Föhl, with music by Thomas Mohr,
 * and published by Oregan Developments in 1994.
 * The recreated version is copyright (c) 2026 David Thomas.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "C99/Types.h"

#include "Magnetoids/Magnetoids.h"

#include "Memory.h"
#include "State.h"

/* ----------------------------------------------------------------------- */

/** Where the music player's name is in the demo, to check the file. */
#define PLAYER_NAME_ADDR 0x49EA8u

const layout_t layout_demo =
{
  0,             /* full */
  0x825Cu,       /* base: Proggy */
  523912u,       /* size */
  0x17704u,      /* ws */
  0,             /* dsym_shift */
  0x176D4u,      /* joystick_flag */
  &ws_demo_fields
};

const layout_t layout_full =
{
  1,             /* full */
  0xA000u,       /* base: Maincode */
  621992u,       /* size */
  0x19B50u,      /* ws */
  0x35A4u,       /* dsym_shift */
  0x19B20u,      /* joystick_flag */
  &ws_full_fields
};

magstate_t *magnetoids_create(const char              *proggy,
                              const magnetoids_host_t *host)
{
  static const char player_name[] = "DSymphonyPlayer";

  magstate_t     *state;
  FILE           *f;
  long            size;
  const layout_t *layout;
  size_t          got;

  state = calloc(1, sizeof(*state));
  if (state == NULL)
    return NULL;

  state->host = *host;

  /* The size says which game it is: the demo's Proggy or the full game's
   * Maincode. Load it where the original loader puts it. */
  f = fopen(proggy, "rb");
  if (f == NULL)
  {
    fprintf(stderr, "magnetoids: cannot open %s\n", proggy);
    goto failure;
  }
  size = -1;
  if (fseek(f, 0, SEEK_END) == 0)
    size = ftell(f);
  rewind(f);

  if (size == (long) layout_demo.size)
    layout = &layout_demo;
  else if (size == (long) layout_full.size)
    layout = &layout_full;
  else
    layout = NULL;

  got = 0;
  if (layout != NULL)
    got = fread(&state->ram[layout->base], 1, layout->size, f);
  fclose(f);

  if (layout == NULL || got != layout->size ||
      memcmp(&state->ram[PLAYER_NAME_ADDR + layout->dsym_shift],
             player_name,
             sizeof(player_name)) != 0)
  {
    fprintf(stderr,
            "magnetoids: %s is neither the demo's Proggy nor the full "
            "game's Maincode\n",
            proggy);
    goto failure;
  }

  state->layout = layout;

  return state;

failure:
  free(state);
  return NULL;
}

void magnetoids_destroy(magstate_t *state)
{
  free(state);
}

int magnetoids_cheat(magstate_t *state)
{
  if (!FULL)
    return 0;

  str_ws(cheat, 1);
  return 1;
}

int magnetoids_start_level(magstate_t *state, long level)
{
  /* The demo holds the spawn lists of three levels only. The full game's
   * levels repeat, and their numbers have room for three digits. */
  if (level < 1 || level > (FULL ? 999 : 3))
    return 0;

  state->start_level = (u32) level - 1;
  return 1;
}
