/**
 * FloatTest.c
 *
 * This file is part of "Magnetoids in C".
 *
 * Checks of the software floating point against hand-worked results of the
 * original ARM code.
 *
 * The original game was written by Frank Föhl, with music by Thomas Mohr,
 * and published by Oregan Developments in 1994.
 * The recreated version is copyright (c) 2026 David Thomas.
 */

#undef NDEBUG
#include <assert.h>
#include <stdio.h>

#include "Float.h"

/* ----------------------------------------------------------------------- */

static void check(s32 m, s32 e, s32 want_m, s32 want_e)
{
  assert(m == want_m);
  assert(e == want_e);
}

int main(void)
{
  s32 m;
  s32 e;

  /* ARM shifts by a register: bottom byte only, sign fill at 32 or more. */
  assert(asr_reg(-8, 1) == -4);
  assert(asr_reg(-8, 40) == -1);
  assert(asr_reg(8, 40) == 0);
  assert(asr_reg(8, 0x101) == 4);
  assert(ror(1u, 3) == 0x20000000u);

  /* 1 + 1 = 2: carry into bit 16, shift right. */
  m = 0x8000;
  e = 15;
  fadd(&m, &e, 0x8000, 15);
  check(m, e, 0x8000, 14);

  /* 1 + 0.5 = 1.5: no carry. */
  m = 0x8000;
  e = 15;
  fadd(&m, &e, 0x8000, 16);
  check(m, e, 0xC000, 15);

  /* 1 - 0.5 = 0.5: unlike signs, normalise left. */
  m = 0x8000;
  e = 15;
  fadd(&m, &e, -0x8000, 16);
  check(m, e, 0x8000, 16);

  /* 1 - 1 = 0: the exponent stays. */
  m = 0x8000;
  e = 15;
  fadd(&m, &e, -0x8000, 15);
  check(m, e, 0, 15);

  /* -1 + -1 = -2: bit 16 is set in the negative sum, so no shift. A
   * negative mantissa is taken as normalised from -&10000 to -&8001. */
  m = -0x8000;
  e = 15;
  fadd(&m, &e, -0x8000, 15);
  check(m, e, -0x10000, 15);

  /* -1 + -0.5 = -1.5: bit 16 set, no shift. */
  m = -0x8000;
  e = 15;
  fadd(&m, &e, -0x8000, 16);
  check(m, e, -0xC000, 15);

  /* -&8001 + -&8001 = -&10002: bit 16 clear in the negative sum, shift
   * right. */
  m = -0x8001;
  e = 15;
  fadd(&m, &e, -0x8001, 15);
  check(m, e, -0x8001, 14);

  /* 1 x 1 = 1. */
  m = 0x8000;
  e = 15;
  fmulsp(&m, &e, 0x8000, 15);
  check(m, e, 0x8000, 15);

  /* 1.5 x 1.5 = 2.25: product reaches bit 16, shift right. */
  m = 0xC000;
  e = 15;
  fmulsp(&m, &e, 0xC000, 15);
  check(m, e, 0x9000, 14);

  /* -1 x 8192 (respawn's distance) = -8192. */
  m = -0x8000;
  e = 15;
  fmulsp(&m, &e, 0x8000, 2);
  check(m, e, -0x8000, 2);

  /* Table entries: 1.0 is &0F008000; -1.0 is &0F018000. */
  funpack(0x0F008000u, &m, &e);
  check(m, e, 0x8000, 15);
  funpack(0x0F018000u, &m, &e);
  check(m, e, -0x8000, 15);

  /* fmuls: +/-1.0 x (&FF00, 9). */
  m = 0x8000;
  e = 15;
  fmuls(&m, &e, 0xFF00, 9);
  check(m, e, 0xFF00, 9);
  m = -0x8000;
  e = 15;
  fmuls(&m, &e, 0xFF00, 9);
  check(m, e, -0xFF00, 9);

  /* itof: 1, -3, 0 and 300. */
  itof(1, &m, &e);
  check(m, e, 0x8000, 15);
  itof(-3, &m, &e);
  check(m, e, -0xC000, 14);
  itof(0, &m, &e);
  check(m, e, 0x8000, 0x7D);
  itof(300, &m, &e);
  check(m, e, 300 << 7, 7);

  printf("FloatTest: all passed\n");

  return 0;
}
