/**
 * Os.c
 *
 * This file is part of "Magnetoids in C".
 *
 * The RISC OS calls that the game makes, on top of the host.
 *
 * The original game was written by Frank Föhl, with music by Thomas Mohr,
 * and published by Oregan Developments in 1994.
 * The recreated version is copyright (c) 2026 David Thomas.
 */

#include <stdio.h>
#include <string.h>

#include "C99/Types.h"

#include "Internal.h"
#include "Memory.h"
#include "Os.h"
#include "State.h"

/* ----------------------------------------------------------------------- */

/** The address of bank 1 or 2. */
static u32 bank_address(int bank)
{
  return SCREEN_BASE + (u32) (bank - 1) * BANK_SIZE;
}

/** Change to a screen mode. Bit 7 of the mode asks for a shadow mode. */
static void change_mode(magstate_t *state, u8 mode)
{
  osstate_t *os;

  os = &state->os;

  /* Conv: only mode 13's layout exists here. The game asks for mode 15 and
   * then for mode 13 with shadow; the screen size is the same for both. */
  os->shadow = (mode & 0x80) != 0;

  /* In a shadow mode the VDU drivers and the display start on bank 2. The
   * game relies on this: it draws its first frame at DisplayStart and then
   * shows bank "0", the default bank, which must be the same one. */
  os->vdu_bank     = os->shadow ? 2 : 1;
  os->display_bank = os->vdu_bank;

  memset(state->screen, 0, sizeof(state->screen));
}

/* ----------------------------------------------------------------------- */

void os_writec(magstate_t *state, u8 r0_char)
{
  osstate_t *os;

  os = &state->os;

  if (os->vdu_pending > 0)
  {
    if (--os->vdu_pending == 0 && os->vdu_code == 22)
      change_mode(state, r0_char);
    return;
  }

  /* Conv: the game sends only VDU 22. Other codes are ignored, so their
   * parameter bytes would be taken as codes. */
  if (r0_char == 22)
  {
    os->vdu_code    = r0_char;
    os->vdu_pending = 1;
  }
}

void os_write0(magstate_t *state, u32 r0_string)
{
  u8 c;

  while ((c = ldrb(state, r0_string++)) != 0)
    putchar(c);
  fflush(stdout);
}

void os_remove_cursors(magstate_t *state)
{
  (void) state; /* there is no text cursor */
}

void os_byte(magstate_t *state, u32 r0, u32 *r1, u32 *r2)
{
  osstate_t *os;
  int        bank;
  int        key;

  os = &state->os;

  switch (r0)
  {
  case 0x13: /* wait for the vertical sync */
    dsym_pump(state); /* Conv: the sound interrupt's work */
    state->host.vsync(state->host.opaque);
    break;

  case 0x15: /* flush a buffer: r1 = 0 is the keyboard's */
    if (*r1 == 0 && state->host.read_key)
      while (state->host.read_key(state->host.opaque) >= 0)
        ;
    break;

  case 0x70: /* select the bank for the VDU drivers */
  case 0x71: /* select the bank on show */
    /* Bank 0 is the default bank: bank 2 in a shadow mode. */
    bank = (int) *r1;
    if (bank == 0)
      bank = os->shadow ? 2 : 1;
    if (r0 == 0x70)
      os->vdu_bank = bank;
    else
      os->display_bank = bank;
    break;

  case 0x81: /* INKEY: with r2 = &FF, r1 is a negative key number */
    if (*r2 == 0xFF)
    {
      /* INKEY -n tests internal key number n - 1. Only the low byte of r1
       * counts, and n - 1 is that byte EOR &FF. */
      if (state->host.key_pressed(state->host.opaque,
                                  (int) ((*r1 & 0xFF) ^ 0xFF)))
        *r1 = *r2 = 0xFF;
      else
        *r1 = *r2 = 0;
    }
    break;

  case 0x7A: /* keyboard scan: the lowest internal key number of 16 or
              * more that is down, else &FF */
    *r1 = 0xFF;
    for (key = 16; key < 128; key++)
      if (state->host.key_pressed(state->host.opaque, key))
      {
        *r1 = (u32) key;
        break;
      }
    break;

  case 0xC8: /* Escape and Break effects: nothing to do */
    break;

  default:
    break;
  }
}

int os_byte_read_buffer(magstate_t *state, u32 r1, u32 *r2)
{
  int c;

  (void) r1; /* the keyboard buffer is the only one */
  c = state->host.read_key ? state->host.read_key(state->host.opaque) : -1;
  if (c < 0)
    return 1; /* empty */
  *r2 = (u32) c;
  return 0;
}

/** A signed 16-bit value at an unaligned address. */
static s32 ldrs16(magstate_t *state, u32 address)
{
  return (s16) (ldrb(state, address) | (ldrb(state, address + 1) << 8));
}

static void strs16(magstate_t *state, u32 address, s32 value)
{
  strb(state, address, (u8) value);
  strb(state, address + 1, (u8) (value >> 8));
}

/**
 * OS_Word &15: the reasons the game uses.
 *
 * Conv: the mouse position is kept here, moved by the host's mouse motion
 * times the multipliers and kept inside the bounding box. The game sets
 * both at start-up.
 */
static void os_mouse(magstate_t *state, u32 r1)
{
  osstate_t *os;
  int        i;
  int        dx;
  int        dy;

  os = &state->os;

  switch (ldrb(state, r1))
  {
  case 1: /* set the bounding box: left, bottom, right, top */
    for (i = 0; i < 4; i++)
      os->mouse_box[i] = ldrs16(state, r1 + 1 + (u32) i * 2);
    break;

  case 2: /* set the multipliers (signed bytes) */
    os->mouse_mul_x = (s8) ldrb(state, r1 + 1);
    os->mouse_mul_y = (s8) ldrb(state, r1 + 2);
    break;

  case 3: /* set the mouse position */
    os->mouse_x = ldrs16(state, r1 + 1);
    os->mouse_y = ldrs16(state, r1 + 3);
    break;

  case 4: /* read the mouse position */
    state->host.mouse_motion(state->host.opaque, &dx, &dy);
    os->mouse_x += dx * os->mouse_mul_x;
    os->mouse_y += dy * os->mouse_mul_y;
    if (os->mouse_x < os->mouse_box[0])
      os->mouse_x = os->mouse_box[0];
    if (os->mouse_x > os->mouse_box[2])
      os->mouse_x = os->mouse_box[2];
    if (os->mouse_y < os->mouse_box[1])
      os->mouse_y = os->mouse_box[1];
    if (os->mouse_y > os->mouse_box[3])
      os->mouse_y = os->mouse_box[3];
    strs16(state, r1 + 1, os->mouse_x);
    strs16(state, r1 + 3, os->mouse_y);
    break;

  default:
    break;
  }
}

void os_word(magstate_t *state, u32 r0, u32 r1)
{
  osstate_t *os;
  u32        now;
  u32        value;

  os  = &state->os;
  now = state->host.centiseconds(state->host.opaque);

  switch (r0)
  {
  case 3: /* read the interval timer: five bytes */
    value = now - os->timer_base;
    strb(state, r1 + 0, (u8) value);
    strb(state, r1 + 1, (u8) (value >> 8));
    strb(state, r1 + 2, (u8) (value >> 16));
    strb(state, r1 + 3, (u8) (value >> 24));
    strb(state, r1 + 4, 0);
    break;

  case 4: /* write the interval timer */
    value = ldrb(state, r1 + 0) | (ldrb(state, r1 + 1) << 8) |
            (ldrb(state, r1 + 2) << 16) | ((u32) ldrb(state, r1 + 3) << 24);
    os->timer_base = now - value;
    break;

  case 0x15: /* pointer and mouse: the first byte is the reason */
    os_mouse(state, r1);
    break;

  default:
    break;
  }
}

void os_read_vdu_variables(magstate_t *state, u32 r0, u32 r1)
{
  u32 var;

  while ((var = ldr(state, r0)) != 0xFFFFFFFFu)
  {
    switch (var)
    {
    case 0x94: /* ScreenStart: where the VDU drivers write */
      str(state, r1, bank_address(state->os.vdu_bank));
      break;

    case 0x95: /* DisplayStart: the bank on show */
      str(state, r1, bank_address(state->os.display_bank));
      break;

    default:
      str(state, r1, 0);
      break;
    }
    r0 += 4;
    r1 += 4;
  }
}

u32 os_read_dynamic_area(magstate_t *state, u32 r0)
{
  (void) state;
  return r0 == 2 ? SCREEN_SIZE : 0;
}

u32 os_binary_to_decimal(magstate_t *state, s32 r0, u32 r1, u32 r2)
{
  char buf[12];
  int  n;
  int  i;

  n = snprintf(buf, sizeof buf, "%ld", (long) r0);
  /* Conv: RISC OS returns a "Buffer overflow" error if the number does not
   * fit. The game's numbers always fit; here the end is cut off. */
  if ((u32) n > r2)
    n = (int) r2;
  for (i = 0; i < n; i++)
    strb(state, r1 + (u32) i, (u8) buf[i]);

  return (u32) n;
}

/* ----------------------------------------------------------------------- */

u8 joystick_io_read(magstate_t *state, u32 addr)
{
  (void) state;
  (void) addr;
  return 0xFF;
}

void joystick_io_write(magstate_t *state, u32 addr, u32 value)
{
  (void) state;
  (void) addr;
  (void) value;
}

/* ----------------------------------------------------------------------- */

const u8 *magnetoids_display(const magstate_t *state)
{
  return &state->screen[(u32) (state->os.display_bank - 1) * BANK_SIZE];
}

u32 magnetoids_palette(u8 pixel)
{
  u32 tint;
  u32 r;
  u32 g;
  u32 b;

  /* Bits: B3 G3 G2 R3 B2 R2 T1 T0. */
  tint = pixel & 3;
  r    = ((pixel >> 4) & 1) << 3 | ((pixel >> 2) & 1) << 2 | tint;
  g    = ((pixel >> 6) & 1) << 3 | ((pixel >> 5) & 1) << 2 | tint;
  b    = ((pixel >> 7) & 1) << 3 | ((pixel >> 3) & 1) << 2 | tint;

  return (r * 17) << 16 | (g * 17) << 8 | (b * 17);
}
