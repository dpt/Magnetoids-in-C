/**
 * Memory.h
 *
 * This file is part of "Magnetoids in C".
 *
 * Loads and stores at the original ARM addresses.
 *
 * The ARM2 is little-endian and the game only does aligned word accesses.
 * These helpers build words from bytes so that the port does not depend on
 * the host's byte order.
 *
 * The original game was written by Frank Föhl, with music by Thomas Mohr,
 * and published by Oregan Developments in 1994.
 * The recreated version is copyright (c) 2026 David Thomas.
 */

#ifndef MAGNETOIDS_MEMORY_H
#define MAGNETOIDS_MEMORY_H

#include <assert.h>

#include "C99/Types.h"

#include "State.h"

/** Map an ARM address to the byte that holds it. */
static inline u8 *mem(magstate_t *state, u32 addr)
{
  if (addr < RAM_SIZE)
    return &state->ram[addr];

  assert(addr - SCREEN_BASE < SCREEN_SIZE);
  return &state->screen[addr - SCREEN_BASE];
}

/** LDRB */
static inline u8 ldrb(magstate_t *state, u32 addr)
{
  return *mem(state, addr);
}

/** STRB */
static inline void strb(magstate_t *state, u32 addr, u8 value)
{
  *mem(state, addr) = value;
}

/** LDR of an aligned word. */
static inline u32 ldr(magstate_t *state, u32 addr)
{
  const u8 *p;

  assert((addr & 3) == 0);
  p = mem(state, addr);
  return p[0] | (p[1] << 8) | (p[2] << 16) | ((u32) p[3] << 24);
}

/** STR of an aligned word. */
static inline void str(magstate_t *state, u32 addr, u32 value)
{
  u8 *p;

  assert((addr & 3) == 0);
  p    = mem(state, addr);
  p[0] = (u8) value;
  p[1] = (u8) (value >> 8);
  p[2] = (u8) (value >> 16);
  p[3] = (u8) (value >> 24);
}

/* Workspace forms. The name is the field's name in Workspace.h. */

/** LDR from a workspace field. */
#define ldr_ws(field) ldr(state, WS + ws_##field)

/** STR to a workspace field. */
#define str_ws(field, value) str(state, WS + ws_##field, value)

/** LDRB from a workspace field. */
#define ldrb_ws(field) ldrb(state, WS + ws_##field)

/** STRB to a workspace field. */
#define strb_ws(field, value) strb(state, WS + ws_##field, value)

#endif /* MAGNETOIDS_MEMORY_H */
