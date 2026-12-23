/**
 * State.h
 *
 * This file is part of "Magnetoids in C".
 *
 * The game state: the original program's memory, the screen memory and the
 * state of the small part of RISC OS that the game uses.
 *
 * The original game was written by Frank Föhl, with music by Thomas Mohr,
 * and published by Oregan Developments in 1994.
 * The recreated version is copyright (c) 2026 David Thomas.
 */

#ifndef MAGNETOIDS_STATE_H
#define MAGNETOIDS_STATE_H

#include "C99/Types.h"

#include "Magnetoids/Magnetoids.h"

#include "Workspace.h"

/* ----------------------------------------------------------------------- */

/**
 * The size of the memory image: room for either game's code above its load
 * address, and the memory the game uses after it.
 */
#define RAM_SIZE 0xB0000u

/** The size of one mode 13 screen bank: 320 x 256 bytes. */
#define BANK_SIZE 0x14000u

/** The size of screen memory: two banks. OS_ReadDynamicArea 2 returns it. */
#define SCREEN_SIZE (2 * BANK_SIZE)

/** Where screen memory starts. Like RISC OS, it ends at &2000000. */
#define SCREEN_BASE (0x2000000u - SCREEN_SIZE)

/** The joystick interface's registers (the Econet slot). */
#define JOYSTICK_BASE 0x33A0000u

/* ----------------------------------------------------------------------- */

/**
 * Where the two games differ in layout: the demo's Proggy and the full
 * game's Maincode hold much the same code, but at other addresses.
 */
typedef struct layout
{
  int  full;           /* 0 for the demo, 1 for the full game */
  u32  base;           /* where the code loads and starts */
  u32  size;           /* the size of the unchanged file */
  u32  ws;             /* the workspace address: r12 in the game code */
  u32  dsym_shift;     /* how far the music player and the song move */
  u32  joystick_flag;  /* the literal that joystick_probe sets */
  const wsfields_t *fields; /* the workspace field offsets */
}
layout_t;

/** The demo and the full game. */
extern const layout_t layout_demo;
extern const layout_t layout_full;

/* ----------------------------------------------------------------------- */

/**
 * The state of the RISC OS services that the game uses.
 *
 * Conv: the original calls RISC OS through SWIs. Os.c gives the same calls
 * on top of the host and keeps their state here.
 */
typedef struct osstate
{
  int vdu_pending; /* bytes still to come for the current VDU code */
  u8  vdu_code;    /* VDU code waiting for its bytes */
  int shadow;      /* the mode is a shadow mode: two banks */
  int vdu_bank;    /* bank the VDU drivers write to: 1 or 2 */
  int display_bank; /* bank on show: 1 or 2 */
  u32 timer_base;  /* host time when the interval timer was 0 */
  s32 mouse_x;     /* mouse position (OS_Word &15) */
  s32 mouse_y;
  s32 mouse_box[4]; /* mouse bounding box: left, bottom, right, top */
  s32 mouse_mul_x; /* mouse multipliers: units a mouse count */
  s32 mouse_mul_y;
}
osstate_t;

/** The game state. Globals are banned: every function takes this. */
struct magstate
{
  magnetoids_host_t host;

  /** Which game is loaded. */
  const layout_t *layout;

  /**
   * The original program's memory, indexed by ARM address. The code loads
   * at layout->base. The game's addresses and pointers stay as they were, so
   * that the C reads like the disassembly.
   */
  u8 ram[RAM_SIZE];

  /** Screen memory at SCREEN_BASE: two banks. */
  u8 screen[SCREEN_SIZE];

  osstate_t os;

  /**
   * The object that the move loop is on (was r8 from $9FAC to $13B9C).
   * Conv: the original keeps it in a register across its sections; here
   * each section is a function, so it lives here.
   */
  u32 object;

  /** The level that a new game starts on, from 0. */
  u32 start_level;
};

/** The workspace address (r12 in the original). */
#define WS (state->layout->ws)

/** Where the code loads. */
#define BASE (state->layout->base)

/** Is the full game loaded, not the demo? */
#define FULL (state->layout->full)

#endif /* MAGNETOIDS_STATE_H */
