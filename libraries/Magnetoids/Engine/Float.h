/**
 * Float.h
 *
 * This file is part of "Magnetoids in C".
 *
 * The game's software floating point and the ARM shifts it relies on.
 *
 * A number is two words (m, e) with the value m x 2^-e. See "Floating
 * point" in docs/code.md. The original inlines each operation as a macro, with
 * different registers at each place (the "variants" in the listing). Here
 * each operation is one function. They keep the original's exact results,
 * including its quirks, which the game's behaviour depends on.
 *
 * The original game was written by Frank Föhl, with music by Thomas Mohr,
 * and published by Oregan Developments in 1994.
 * The recreated version is copyright (c) 2026 David Thomas.
 */

#ifndef MAGNETOIDS_FLOAT_H
#define MAGNETOIDS_FLOAT_H

#include "C99/Types.h"

/* ----------------------------------------------------------------------- */

/**
 * An ARM arithmetic shift right by a register.
 *
 * The ARM uses only the bottom byte of the register. A shift of 32 or more
 * gives the sign in every bit.
 */
static inline s32 asr_reg(s32 value, u32 shift)
{
  shift &= 0xFF;
  if (shift >= 32)
    return value < 0 ? -1 : 0;
  /* Conv: >> of a negative value is implementation-defined in C. */
  return value < 0 ? ~(~value >> shift) : value >> shift;
}

/** An ARM rotate right by a constant from 1 to 31. */
static inline u32 ror(u32 value, int shift)
{
  return (value >> shift) | (value << (32 - shift));
}

/**
 * An ARM rotate right by a register.
 *
 * The ARM uses only the bottom byte of the register, and a rotate by a
 * multiple of 32 leaves the value as it is.
 */
static inline u32 ror_reg(u32 value, u32 shift)
{
  shift &= 0x1F;
  return shift == 0 ? value : ror(value, (int) shift);
}

/* ----------------------------------------------------------------------- */

/**
 * $8B94: FADD: (m, e) := (m, e) + (m2, e2), then normalise.
 *
 * Shifts the operand with the larger exponent (the smaller value) to line
 * up with the other and adds. With like signs, the sum is shifted right
 * once if it carries into bit 16. With unlike signs, it is shifted left
 * until bit 15 is set (positive) or clear (negative). A zero sum keeps the
 * exponent.
 *
 * Conv: quirks preserved: a negative sum is taken to be normalised when
 * bit 16 is set; an exponent difference of 256 or more uses only its
 * bottom byte.
 *
 * \param[in,out] m  Mantissa of the first operand and the result.
 * \param[in,out] e  Exponent of the first operand and the result.
 * \param[in]     m2 Mantissa of the second operand.
 * \param[in]     e2 Exponent of the second operand.
 */
static inline void fadd(s32 *m, s32 *e, s32 m2, s32 e2)
{
  s32  r0; /* mantissa (was r2 at $8B94) */
  s32  r1; /* exponent (was r3) */
  int  unlike;

  r0     = *m;
  r1     = *e;
  unlike = (r0 ^ m2) < 0; /* TEQ */

  /* Line up the exponents and add. */
  r1 -= e2;
  if (r1 < 0)
  {
    r1  = -r1;
    r0 += asr_reg(m2, (u32) r1);
    r1  = e2 - r1;
  }
  else
  {
    r0 = m2 + asr_reg(r0, (u32) r1);
    r1 = e2;
  }

  if (!unlike)
  {
    if (r0 >= 0)
    {
      if (r0 & 0x10000)
      {
        r0 = asr_reg(r0, 1);
        r1--;
      }
    }
    else
    {
      if ((r0 & 0x10000) == 0)
      {
        r0 = asr_reg(r0, 1);
        r1--;
      }
    }
  }
  else if (r0 > 0)
  {
    while ((r0 & 0x8000) == 0)
    {
      r0 = (s32) ((u32) r0 << 1);
      r1++;
    }
  }
  else if (r0 < 0)
  {
    while (r0 & 0x8000)
    {
      r0 = (s32) ((u32) r0 << 1);
      r1++;
    }
  }

  *m = r0;
  *e = r1;
}

/**
 * $8B50: FMULSP: (m, e) := (m, e) x (m2, e2).
 *
 * Multiplies the mantissas, keeps bits 15 and up of the product and shifts
 * right once more if the result reaches bit 16. With unlike signs it
 * multiplies the negated first mantissa and negates the result.
 *
 * Conv: quirk preserved: the product is the bottom 32 bits only, so large
 * mantissas overflow as on the ARM. The result is not normalised up.
 *
 * \param[in,out] m  Mantissa of the first operand and the result.
 * \param[in,out] e  Exponent of the first operand and the result.
 * \param[in]     m2 Mantissa of the second operand. (was sp at $8B50)
 * \param[in]     e2 Exponent of the second operand. (was lr)
 */
static inline void fmulsp(s32 *m, s32 *e, s32 m2, s32 e2)
{
  u32 r0; /* mantissa (was r0) */
  s32 r1; /* exponent (was r1) */

  r1 = *e + e2 - 0xF;
  if ((*m ^ m2) >= 0) /* TEQ */
  {
    r0 = ((u32) *m * (u32) m2) >> 15;
    if (r0 & 0x10000)
    {
      r0 >>= 1;
      r1--;
    }
  }
  else
  {
    r0 = ((0u - (u32) *m) * (u32) m2) >> 15;
    if (r0 & 0x10000)
    {
      r0 >>= 1;
      r1--;
    }
    r0 = 0u - r0;
  }

  *m = (s32) r0;
  *e = r1;
}

/**
 * Unpack a maths table entry: the exponent in the top byte and a signed
 * 17-bit mantissa in bits 16-0.
 *
 * The original does it inline: LSR #24, then LSL #15 and ASR #15.
 *
 * \param[in]  word The table entry.
 * \param[out] m    The mantissa.
 * \param[out] e    The exponent.
 */
static inline void funpack(u32 word, s32 *m, s32 *e)
{
  *e = (s32) (word >> 24);
  *m = asr_reg((s32) (word << 15), 15);
}

/**
 * Signed multiply: (m, e) := (m, e) x (m2, e2), as inline at $1043C.
 *
 * Unlike FMULSP it does not split on the signs: it halves the first
 * mantissa, multiplies and keeps bits 14 and up. A positive result that
 * reaches bit 16, or a negative one that leaves it, shifts right once more.
 *
 * \param[in,out] m  Mantissa of the first operand and the result.
 * \param[in,out] e  Exponent of the first operand and the result.
 * \param[in]     m2 Mantissa of the second operand. (was r6 at $1043C)
 * \param[in]     e2 Exponent of the second operand. (was r7)
 */
static inline void fmuls(s32 *m, s32 *e, s32 m2, s32 e2)
{
  s32 r2; /* mantissa (was r2) */
  s32 r3; /* exponent (was r3) */

  r3 = *e + e2 - 0xF;
  r2 = asr_reg((s32) ((u32) asr_reg(*m, 1) * (u32) m2), 14);
  if (r2 >= 0 ? (r2 & 0x10000) != 0 : (r2 & 0x10000) == 0)
  {
    r2 = asr_reg(r2, 1);
    r3--;
  }

  *m = r2;
  *e = r3;
}

/**
 * ITOF: (m, e) := float(v), as inline at $108A4.
 *
 * Finds the top set bit of |v| and shifts it to bit 15. Zero becomes
 * (&8000, &7D), which is 2^-110.
 *
 * Conv: quirk preserved: the byte search compares signed, so &80000000
 * becomes (0, &F).
 *
 * \param[in]  v The integer. (was r4)
 * \param[out] m The mantissa. (was r0)
 * \param[out] e The exponent. (was r1)
 */
static inline void itof(s32 v, s32 *m, s32 *e)
{
  u32 r4; /* |v| (was r4) */
  s32 r1; /* top bit, then the shift (was r1) */
  u32 r0; /* mantissa (was r0) */
  int b;  /* bit to test */

  if (v == 0)
  {
    *m = 0x8000;
    *e = 0x7D;
    return;
  }

  r4 = v < 0 ? 0u - (u32) v : (u32) v;
  if ((s32) r4 < 0x100)
    r1 = 0;
  else if ((s32) r4 < 0x10000)
    r1 = 8;
  else if ((s32) r4 < 0x1000000)
    r1 = 0x10;
  else
    r1 = 0x18;
  r0 = r4 >> r1;
  for (b = 7; b >= 1; b--)
  {
    if (r0 & (1u << b))
    {
      r1 += b;
      break;
    }
  }
  r1 -= 0xF;
  r0 = r1 >= 0 ? r4 >> r1 : r4 << -r1;
  r1 = -r1;
  if (v < 0)
    r0 = 0u - r0;

  *m = (s32) r0;
  *e = r1;
}

#endif /* MAGNETOIDS_FLOAT_H */
