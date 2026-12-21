/**
 * SoundTest.c
 *
 * This file is part of "Magnetoids in C".
 *
 * Runs the game headless on the title screen for eight seconds and checks
 * the levels of the title tune that the DSymphony player makes.
 *
 * Usage: SoundTest path/to/Proggy
 *        SoundTest path/to/Maincode
 *
 * The test needs the user's own unchanged Proggy or the full game's
 * Maincode. Without it, the test
 * returns 77, which CTest takes as "skipped".
 *
 * The original game was written by Frank Föhl, with music by Thomas Mohr,
 * and published by Oregan Developments in 1994.
 * The recreated version is copyright (c) 2026 David Thomas.
 */

#include <math.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>

#include "C99/Types.h"

#include "Magnetoids/Magnetoids.h"

/* ----------------------------------------------------------------------- */

#define SKIP 77

/** The vertical syncs to run once the sound starts: 50 a second. The game
 * first waits 1.3 s with the player not yet set up. */
#define VSYNCS (8 * 50)

/** Seconds of sound kept for the checks. */
#define SECONDS 8

typedef struct test
{
  jmp_buf quit;
  int     vsyncs;
  int     sound_vsyncs; /* vertical syncs since the sound started */
  int     rate;      /* the rate of the last sound given, Hz */
  int     rate_bad;   /* not 0 if a buffer came at another rate */
  long    pushed;     /* frames given */
  long    played;     /* frames a real device would have played */
  double  sum[SECONDS][2]; /* sum of squares a second, left and right */
  long    peak;
}
test_t;

/* ----------------------------------------------------------------------- */

static void vsync(void *opaque)
{
  test_t *test;

  test = opaque;
  test->vsyncs++;
  if (test->rate == 0)
    return; /* no sound yet */
  test->played += test->rate / 50; /* a device plays 20 ms a frame */
  if (++test->sound_vsyncs >= VSYNCS)
    longjmp(test->quit, 1);
}

static int key_pressed(void *opaque, int key)
{
  (void) opaque;
  (void) key;
  return 0;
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

static void sound_play(void *opaque, const s16 *samples, int frames,
                       int rate_hz)
{
  test_t *test;
  int     i;
  long    second;
  int     c;
  long    s;

  test = opaque;
  if (test->rate != 0 && rate_hz != test->rate)
    test->rate_bad = 1;
  test->rate = rate_hz;
  for (i = 0; i < frames; i++)
  {
    second = (test->pushed + i) / rate_hz;
    if (second >= SECONDS)
      break;
    for (c = 0; c < 2; c++)
    {
      s = samples[2 * i + c];
      test->sum[second][c] += (double) s * s;
      if (labs(s) > test->peak)
        test->peak = labs(s);
    }
  }
  test->pushed += frames;
}

static int sound_queued(void *opaque)
{
  test_t *test;
  long    queued;

  test   = opaque;
  queued = test->pushed - test->played;
  return queued > 0 ? (int) queued : 0;
}

/* ----------------------------------------------------------------------- */

int main(int argc, char *argv[])
{
  FILE              *f;
  static test_t      test;
  magnetoids_host_t  services;
  magstate_t        *game;
  int                failed;
  int                s;
  double             left;
  double             right;
  long               want;

  if (argc != 2 || (f = fopen(argv[1], "rb")) == NULL)
  {
    printf("SoundTest: no Proggy given: skipped\n");
    return SKIP;
  }
  fclose(f);

  services.opaque       = &test;
  services.vsync        = vsync;
  services.key_pressed  = key_pressed;
  services.read_key     = NULL;
  services.centiseconds = centiseconds;
  services.mouse_motion = mouse_motion;
  services.sound_play   = sound_play;
  services.sound_queued = sound_queued;

  game = magnetoids_create(argv[1], &services);
  if (game == NULL)
  {
    printf("SoundTest: Proggy not loaded: skipped\n");
    return SKIP;
  }
  if (setjmp(test.quit) == 0)
    magnetoids_run(game);
  magnetoids_destroy(game);

  failed = 0;
  printf("rate %d Hz, %ld frames, peak %ld\n", test.rate, test.pushed,
         test.peak);
  for (s = 0; s < SECONDS; s++)
  {
    left  = sqrt(test.sum[s][0] / test.rate);
    right = sqrt(test.sum[s][1] / test.rate);
    printf("%ds: RMS left %6.0f right %6.0f\n", s, left, right);
    /* The demo's tune starts in the second second (the full game's in the
     * first); from the third on, both channels must carry it. */
    if (s >= 2 && (left < 300 || right < 300))
    {
      printf("FAIL: second %d is too quiet\n", s);
      failed = 1;
    }
  }

  /* The title plays 8 voices at a sample period of 24 us. */
  if (test.rate != 41666 || test.rate_bad)
  {
    printf("FAIL: rate %d, not 41666 throughout\n", test.rate);
    failed = 1;
  }

  /* dsym_pump keeps about 80 ms ahead of a 50 Hz device. */
  want = (long) test.sound_vsyncs * (test.rate / 50);
  if (test.pushed < want || test.pushed > want + test.rate / 6)
  {
    printf("FAIL: %ld frames given, want about %ld\n", test.pushed, want);
    failed = 1;
  }

  /* Eight full voices at once reach 31616; past that the mix is wrong. */
  if (test.peak > 31616)
  {
    printf("FAIL: peak %ld is past the mixer's range\n", test.peak);
    failed = 1;
  }

  printf(failed ? "SoundTest: failed\n" : "SoundTest: passed\n");
  return failed;
}
