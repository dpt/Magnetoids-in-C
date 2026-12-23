/**
 * PlayTest.c
 *
 * This file is part of "Magnetoids in C".
 *
 * Plays the full game headless: starts a game from the title screen, flies
 * with fire held, then gives a score of 50000 and presses Escape to end
 * the game. Checks that the score enters the high-score table at the top,
 * that the name typed is written into the table and that the game goes
 * back to the title.
 *
 * Usage: PlayTest path/to/Maincode [start level]
 *
 * The test needs the user's own unchanged Maincode. Without it, or given
 * the demo's Proggy, the test returns 77, which CTest takes as "skipped".
 *
 * The original game was written by Frank Föhl, with music by Thomas Mohr,
 * and published by Oregan Developments in 1994.
 * The recreated version is copyright (c) 2026 David Thomas.
 */

#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "C99/Types.h"

#include "Magnetoids/Magnetoids.h"

#include "Memory.h"

/* ----------------------------------------------------------------------- */

#define SKIP 77

/** The score given before the game ends: above the best, 25000. */
#define SCORE 50000

/** The vertical syncs to fly before the game is ended. */
#define FLY_VSYNCS (10 * 50)

/** The vertical syncs each phase may take before the test fails. */
#define PHASE_VSYNCS (60 * 50)

/** The internal key number of Escape (INKEY -113). */
#define KEY_ESCAPE 112

/** The name typed, with Return. */
static const char typed[] = "Test\r";

typedef enum phase
{
  phase_TITLE,  /* fire held until a game starts */
  phase_FLY,    /* fire held for FLY_VSYNCS */
  phase_ESCAPE, /* Escape held until the game ends */
  phase_NAME,   /* the name typed until the title comes back */
  phase_DONE
}
phase_t;

typedef struct test
{
  jmp_buf     quit;
  magstate_t *state;
  phase_t     phase;
  int         vsyncs;       /* in all */
  int         phase_vsyncs; /* in this phase */
  int         typed_pos;    /* characters of typed given */
  int         lives_flying; /* lives at the end of phase_FLY */
  u32         level_flying; /* level at the end of phase_FLY */
  u32         score_flying; /* score at the end of phase_FLY */
}
test_t;

/* ----------------------------------------------------------------------- */

static void next_phase(test_t *test, phase_t phase)
{
  test->phase        = phase;
  test->phase_vsyncs = 0;
}

static void vsync(void *opaque)
{
  test_t     *test;
  magstate_t *state; /* for ldr_ws */
  u32         game_state;

  test  = opaque;
  state = test->state;
  test->vsyncs++;
  if (++test->phase_vsyncs > PHASE_VSYNCS)
  {
    printf("FAIL: phase %d took too long\n", test->phase);
    longjmp(test->quit, 1);
  }

  game_state = ldr_ws(game_state);
  switch (test->phase)
  {
  case phase_TITLE:
    if (game_state == 1)
      next_phase(test, phase_FLY);
    break;

  case phase_FLY:
    if (game_state != 1)
    {
      printf("FAIL: the game ended while flying\n");
      longjmp(test->quit, 1);
    }
    if (test->phase_vsyncs >= FLY_VSYNCS)
    {
      test->lives_flying = (int) ldr_ws(lives);
      test->level_flying = ldr_ws(level);
      test->score_flying = ldr_ws(score);
      printf("flying: level %u, lives %d, score %u\n",
             (unsigned) test->level_flying, test->lives_flying,
             (unsigned) test->score_flying);
      str_ws(score, SCORE);
      next_phase(test, phase_ESCAPE);
    }
    break;

  case phase_ESCAPE:
    if (game_state == 2)
    {
      next_phase(test, phase_NAME);
    }
    else if (game_state == 0)
    {
      printf("FAIL: back to the title without name entry\n");
      longjmp(test->quit, 1);
    }
    break;

  case phase_NAME:
    if (game_state == 0)
    {
      next_phase(test, phase_DONE);
      longjmp(test->quit, 1);
    }
    break;

  case phase_DONE:
    break;
  }
}

static int key_pressed(void *opaque, int key)
{
  test_t     *test;
  magstate_t *state; /* for ldr_ws */
  int         fire;

  test  = opaque;
  state = test->state;
  fire  = (int) ((ldr_ws(fire_key) & 0xFF) ^ 0xFF);
  switch (test->phase)
  {
  case phase_TITLE:
  case phase_FLY:
    return key == fire;
  case phase_ESCAPE:
    return key == KEY_ESCAPE;
  default:
    return 0;
  }
}

static int read_key(void *opaque)
{
  test_t *test;

  test = opaque;
  if (test->phase != phase_NAME || typed[test->typed_pos] == '\0')
    return -1;
  return (u8) typed[test->typed_pos++];
}

static u32 centiseconds(void *opaque)
{
  test_t *test;

  test = opaque;
  return (u32) test->vsyncs * 2;
}

static void mouse_motion(void *opaque, int *dx, int *dy)
{
  (void) opaque;
  *dx = 0;
  *dy = 0;
}

/* ----------------------------------------------------------------------- */

int main(int argc, char *argv[])
{
  static test_t     test;
  long              level;
  magnetoids_host_t services;
  magstate_t       *state;
  int               failed;
  const u8         *row;

  if (argc < 2)
  {
    printf("PlayTest: no Maincode given: skipped\n");
    return SKIP;
  }
  level = argc > 2 ? strtol(argv[2], NULL, 10) : 1;

  services.opaque       = &test;
  services.vsync        = vsync;
  services.key_pressed  = key_pressed;
  services.read_key     = read_key;
  services.centiseconds = centiseconds;
  services.mouse_motion = mouse_motion;
  services.sound_play   = NULL;
  services.sound_queued = NULL;

  state = magnetoids_create(argv[1], &services);
  if (state == NULL || !FULL)
  {
    printf("PlayTest: Maincode not loaded: skipped\n");
    if (state != NULL)
      magnetoids_destroy(state);
    return SKIP;
  }
  test.state = state;
  if (magnetoids_start_level(state, 0) ||
      magnetoids_start_level(state, 1000) ||
      !magnetoids_start_level(state, level))
  {
    printf("FAIL: want start levels 1 to 999 only\n");
    magnetoids_destroy(state);
    return 1;
  }
  if (setjmp(test.quit) == 0)
    magnetoids_run(state);

  failed = test.phase != phase_DONE;
  if (!failed)
  {
    /* A new game starts with lives 2 on the start level (level 0 is shown
     * as 1). Flying with fire held must not lose a life in FLY_VSYNCS. On
     * level 1 it must also hit something; on others it may not. */
    if (test.lives_flying != 2 || test.level_flying != (u32) level - 1 ||
        (level == 1 && test.score_flying == 0))
    {
      printf("FAIL: lives %d, level %u and score %u while flying, want 2, "
             "%ld and, on level 1, more than 0\n", test.lives_flying,
             (unsigned) test.level_flying, (unsigned) test.score_flying,
             level - 1);
      failed = 1;
    }

    /* The score goes to the top of the table; the others move down. */
    printf("high scores: %u %u %u\n", (unsigned) ldr_ws(hiscore_1),
           (unsigned) ldr_ws(hiscore_2), (unsigned) ldr_ws(hiscore_3));
    if (ldr_ws(hiscore_1) != SCORE || ldr_ws(hiscore_2) != 25000 ||
        ldr_ws(hiscore_3) != 10000)
    {
      printf("FAIL: want high scores %d 25000 10000\n", SCORE);
      failed = 1;
    }

    /* The top row's text line: the name in upper case, a space over the
     * cursor, then the score: five digits go 11 characters in. */
    row = mem(state, WS + ws_credits_text + 0x84);
    printf("top row: \"%.20s\"\n", (const char *) row);
    if (memcmp(row, "TEST ", 5) != 0 || memchr(row, '<', 20) != NULL ||
        memcmp(row + 11, "50000", 5) != 0)
    {
      printf("FAIL: want the row to hold TEST and 50000\n");
      failed = 1;
    }
  }

  magnetoids_destroy(state);
  printf(failed ? "PlayTest: failed\n" : "PlayTest: passed\n");
  return failed;
}
