/**
 * DroneTest.c
 *
 * This file is part of "Magnetoids in C".
 *
 * Plays the full game headless to check the code that the demo lacks: the
 * title cheat, the level skip, the carriers (type 7) that launch fighters
 * (type 8) and the drone (object 7) that flies with the ship.
 *
 * It types the cheat on the title screen and starts a game, then presses
 * Page Up until level 11, the first with a carrier, and waits for a
 * fighter. Then it puts a drone power-up (type &E) on the ship, holds
 * thrust and checks that, after a second to settle, the drone keeps to
 * the ship. Last, Escape
 * destroys the ship, which must take the drone with it. The ship's shield
 * is kept full until then, so the enemies cannot end the game first.
 *
 * Usage: DroneTest path/to/Maincode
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
#include <string.h>

#include "C99/Types.h"

#include "Magnetoids/Magnetoids.h"

#include "Internal.h"
#include "Memory.h"

/* ----------------------------------------------------------------------- */

#define SKIP 77

/** The level to skip to: `level` 10 is level 11, the first carrier's. */
#define CARRIER_LEVEL 10

/** The vertical syncs to hold thrust with the drone. */
#define DRONE_VSYNCS (5 * 50)

/** The vertical syncs the drone may take to settle on the ship. */
#define SETTLE_VSYNCS 50

/** The vertical syncs each phase may take before the test fails. */
#define PHASE_VSYNCS (60 * 50)

/** Internal key numbers (INKEY -n tests n - 1). */
#define KEY_ESCAPE  112 /* INKEY -113 */
#define KEY_PAGE_UP 63  /* INKEY -64 */

typedef enum phase
{
  phase_CHEAT,    /* the cheat typed until it takes */
  phase_START,    /* fire held until a game starts */
  phase_SKIP,     /* Page Up pressed until CARRIER_LEVEL */
  phase_FIGHTER,  /* waiting for a carrier to launch a fighter */
  phase_DRONE,    /* waiting for the drone to join */
  phase_FLY,      /* thrust held with the drone */
  phase_ESCAPE,   /* Escape held until the game ends */
  phase_DONE
}
phase_t;

static const char *phase_names[] =
{
  "cheat", "start", "skip", "fighter", "drone", "fly", "escape", "done"
};

typedef struct test
{
  jmp_buf     quit;
  magstate_t *state;
  phase_t     phase;
  int         vsyncs;       /* in all */
  int         phase_vsyncs; /* in this phase */
  int         page_up;      /* Page Up is down until level_skip sees it */
  u32         level_seen;   /* level when Page Up was last pressed */
  int         drone_apart;  /* vsyncs in phase_FLY, once settled, with the
                               drone away */
  int         ship_moved;   /* the ship moved in phase_FLY */
  u32         ship_now[6];  /* the ship's position, as floats */
  u32         ship_before[6]; /* and the one before it changed */
  u32         ship_start[3]; /* the ship's position as phase_FLY began */
}
test_t;

/* ----------------------------------------------------------------------- */

static void fail(test_t *test, const char *message)
{
  printf("FAIL: %s\n", message);
  longjmp(test->quit, 1);
}

static void next_phase(test_t *test, phase_t phase)
{
  printf("%5d: %s\n", test->vsyncs, phase_names[phase]);
  test->phase        = phase;
  test->phase_vsyncs = 0;
}

/** Find an object of the given type in the given list, active or not as
 * wanted. END_MARKER if there is none. */
static u32 find(magstate_t *state, u32 list, u32 type, int active)
{
  u32 object;

  for (; (object = ldr(state, list)) != END_MARKER; list += 4)
    if (ldrb(state, object + obj_TYPE) == type &&
        (ldrb(state, object + obj_ACTIVE) != 0) == active)
      return object;
  return END_MARKER;
}

/** Put a drone power-up on the ship, as make_drop leaves one. */
static void drop_drone(test_t *test)
{
  magstate_t *state; /* for ldr_ws */
  u32         power;
  u32         ship;
  u32         list;
  int         i;

  state = test->state;
  power = find(state, WS + ws_objects, 0xE, 0);
  if (power == END_MARKER)
    fail(test, "no free drone power-up");
  ship = ldr_ws(objects);
  for (i = 0; i < 24; i += 4)
    str(state, power + obj_POSITION + (u32) i,
        ldr(state, ship + obj_POSITION + (u32) i));
  str(state, power + obj_SHIELD, ldr(state, power + obj_STRENGTH));
  strb(state, power + obj_ACTIVE, 1);
  for (list = WS + ws_enemies; ldr(state, list) != END_MARKER; list += 4)
    ;
  str(state, list, power);
  str(state, list + 4, END_MARKER);
}

static void vsync(void *opaque)
{
  test_t     *test;
  magstate_t *state; /* for ldr_ws */
  u32         ship;
  u32         drone;
  u32         game_state;
  int         i;

  test  = opaque;
  state = test->state;
  test->vsyncs++;
  if (++test->phase_vsyncs > PHASE_VSYNCS)
  {
    printf("FAIL: phase %s took too long\n", phase_names[test->phase]);
    longjmp(test->quit, 1);
  }

  ship       = ldr_ws(objects);
  drone      = ldr_ws(objects + 0x1C);
  game_state = ldr_ws(game_state);
  if (test->phase >= phase_SKIP && test->phase < phase_ESCAPE)
  {
    if (game_state != 1)
      fail(test, "the game ended early");
    str(state, ship + obj_SHIELD, ldr(state, ship + obj_STRENGTH));
  }

  switch (test->phase)
  {
  case phase_CHEAT:
    if (ldr_ws(cheat) == 1)
      next_phase(test, phase_START);
    break;

  case phase_START:
    if (game_state == 1)
    {
      next_phase(test, phase_SKIP);
      test->level_seen = 0xFFFFFFFFu; /* press at once */
    }
    break;

  case phase_SKIP:
    if (ldr_ws(level) == CARRIER_LEVEL)
      next_phase(test, phase_FIGHTER);
    else if ((s32) ldr_ws(level) > CARRIER_LEVEL) /* -1 before level 0 */
      fail(test, "skipped past the carrier's level");
    else if (ldr_ws(level) != test->level_seen)
    {
      /* One press ends the level; wait for the next before another. */
      test->level_seen = ldr_ws(level);
      test->page_up    = 1;
    }
    break;

  case phase_FIGHTER:
    if (find(state, WS + ws_enemies, 8, 1) != END_MARKER)
    {
      if (find(state, WS + ws_enemies, 7, 1) == END_MARKER)
        fail(test, "a fighter with no carrier");
      next_phase(test, phase_DRONE);
      if (ldrb(state, drone + obj_ACTIVE) != 0 || ldrb_ws(got_drone) != 0)
        fail(test, "the drone flies before its power-up");
      drop_drone(test);
    }
    break;

  case phase_DRONE:
    if (ldrb_ws(got_drone) == 1 && ldrb(state, drone + obj_ACTIVE) != 0)
    {
      next_phase(test, phase_FLY);
      for (i = 0; i < 3; i++)
        test->ship_start[i] = ldr(state, ship + obj_POSITION + (u32) i * 8);
    }
    break;

  case phase_FLY:
    /* The drone takes the ship's position before the ship moves, so it is
     * where the ship was a frame ago. A frame can span two vsyncs, so keep
     * the ship's last two positions. */
    for (i = 0; i < 6; i++)
      if (ldr(state, ship + obj_POSITION + (u32) i * 4) != test->ship_now[i])
        break;
    if (i < 6)
    {
      memcpy(test->ship_before, test->ship_now, sizeof(test->ship_now));
      for (i = 0; i < 6; i++)
        test->ship_now[i] = ldr(state, ship + obj_POSITION + (u32) i * 4);
    }

    /* The drone joins with velocity 0 x 2^-1 from the data. Until drag
     * takes that exponent past the position's, adding it loses the
     * position, as the original's FADD does. After that settling the
     * drone must be where the ship was, word for word. */
    for (i = 0; i < 6; i++)
    {
      if (test->phase_vsyncs > SETTLE_VSYNCS &&
          ldr(state, drone + obj_POSITION + (u32) i * 4) !=
          test->ship_before[i])
      {
        test->drone_apart++;
        break;
      }
    }
    for (i = 0; i < 3; i++)
      if (ldr(state, ship + obj_POSITION + (u32) i * 8) !=
          test->ship_start[i])
        test->ship_moved = 1;
    if (test->phase_vsyncs >= DRONE_VSYNCS)
      next_phase(test, phase_ESCAPE);
    break;

  case phase_ESCAPE:
    /* Release Escape as the game ends: on the title it would quit. */
    if (game_state != 1)
    {
      if (ldrb(state, drone + obj_ACTIVE) != 0 || ldrb_ws(got_drone) != 0)
        fail(test, "the drone outlived the ship");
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
  u32         pos;

  test  = opaque;
  state = test->state;
  switch (test->phase)
  {
  case phase_CHEAT:
    /* The next letter, as an internal key number. */
    pos = ldr_ws(cheat_pos);
    return pos < 0x11 &&
           key == ldrb(state, WS + ws_cheat_keys + pos) - 1;
  case phase_START:
    return key == (int) ((ldr_ws(fire_key) & 0xFF) ^ 0xFF);
  case phase_SKIP:
    /* One read: level_skip waits while Page Up is held. */
    if (key != KEY_PAGE_UP || !test->page_up)
      return 0;
    test->page_up = 0;
    return 1;
  case phase_FLY:
    return key == (int) ((ldr_ws(thrust_key) & 0xFF) ^ 0xFF);
  case phase_ESCAPE:
    return key == KEY_ESCAPE;
  default:
    return 0;
  }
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
  static test_t      test;
  magnetoids_host_t  services;
  magstate_t        *state;
  int                failed;

  if (argc != 2)
  {
    printf("DroneTest: no Maincode given: skipped\n");
    return SKIP;
  }

  services.opaque       = &test;
  services.vsync        = vsync;
  services.key_pressed  = key_pressed;
  services.read_key     = NULL;
  services.centiseconds = centiseconds;
  services.mouse_motion = mouse_motion;
  services.sound_play   = NULL;
  services.sound_queued = NULL;

  state = magnetoids_create(argv[1], &services);
  if (state == NULL || !FULL)
  {
    printf("DroneTest: Maincode not loaded: skipped\n");
    if (state != NULL)
      magnetoids_destroy(state);
    return SKIP;
  }
  test.state = state;
  if (setjmp(test.quit) == 0)
    magnetoids_run(state);
  magnetoids_destroy(state);

  failed = test.phase != phase_DONE;
  if (!failed)
  {
    printf("drone away from the ship on %d of %d vsyncs\n", test.drone_apart,
           DRONE_VSYNCS - SETTLE_VSYNCS);
    if (!test.ship_moved)
    {
      printf("FAIL: the ship did not move with thrust held\n");
      failed = 1;
    }
    if (test.drone_apart != 0)
    {
      printf("FAIL: the drone left the ship\n");
      failed = 1;
    }
  }

  printf(failed ? "DroneTest: failed\n" : "DroneTest: passed\n");
  return failed;
}
