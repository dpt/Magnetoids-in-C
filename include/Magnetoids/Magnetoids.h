/**
 * Magnetoids.h
 *
 * This file is part of "Magnetoids in C".
 *
 * The public interface of the game: create it from the original Proggy (the
 * demo) or Maincode (the full game) file, run it, destroy it. The host
 * supplies the display, the keyboard and the clock through
 * magnetoids_host_t. The game code never calls SDL or any other
 * platform library itself.
 *
 * The original game was written by Frank Föhl, with music by Thomas Mohr,
 * and published by Oregan Developments in 1994.
 * The recreated version is copyright (c) 2026 David Thomas.
 */

#ifndef MAGNETOIDS_H
#define MAGNETOIDS_H

#include "C99/Types.h"

/** The width of the mode 13 screen, in pixels. */
#define MAGNETOIDS_WIDTH 320

/** The height of the mode 13 screen, in pixels. */
#define MAGNETOIDS_HEIGHT 256

/** The opaque game state. */
typedef struct magstate magstate_t;

/**
 * The services the host gives to the game.
 *
 * Each callback gets the opaque pointer as its first argument.
 */
typedef struct magnetoids_host
{
  void *opaque;

  /**
   * Wait for the next vertical sync (OS_Byte &13) and show the bank that
   * magnetoids_display returns. The host leaves the game from here (for
   * example with longjmp) if the user closes the window.
   */
  void (*vsync)(void *opaque);

  /**
   * Is the key with this RISC OS internal key number pressed? (INKEY with
   * the number negated and less 1, for example 112 for Escape.)
   */
  int (*key_pressed)(void *opaque, int key);

  /**
   * Take the next character from the keyboard buffer (OS_Byte &91): ASCII,
   * with 13 for Return and 127 for Delete. -1 if the buffer is empty. NULL
   * if the host has no buffer; then it is always empty.
   */
  int (*read_key)(void *opaque);

  /** The time in centiseconds from any fixed point. */
  u32 (*centiseconds)(void *opaque);

  /**
   * The mouse's movement since the last call, in mouse counts: x to the
   * right and y up, as on RISC OS.
   */
  void (*mouse_motion)(void *opaque, int *dx, int *dy);

  /**
   * Queue sound: frames of 16-bit stereo, left then right, at rate_hz.
   * The rate changes when the game sets a new sample period. NULL if the
   * host has no sound; then sound_queued is not called.
   */
  void (*sound_play)(void *opaque, const s16 *samples, int frames,
                     int rate_hz);

  /** The frames of sound queued and not yet played. */
  int (*sound_queued)(void *opaque);
}
magnetoids_host_t;

/**
 * Create the game from the original Proggy (the demo) or Maincode (the full
 * game) file. Its size says which.
 *
 * \param[in] proggy Path of the unchanged Proggy or Maincode file.
 * \param[in] host   The host's services. Copied.
 *
 * \return The new game, or NULL if the file cannot be read or is not the
 *         expected one.
 */
magstate_t *magnetoids_create(const char              *proggy,
                              const magnetoids_host_t *host);

/** Destroy the game. */
void magnetoids_destroy(magstate_t *state);

/**
 * Turn on the full game's own cheat, as if its code had been typed on the
 * title screen: during play, Page Up and Page Down change the level. Call
 * it before magnetoids_run.
 *
 * \param[in] state The game.
 *
 * \return 1 if the cheat is on, or 0 for the demo, which has no cheat.
 */
int magnetoids_cheat(magstate_t *state);

/**
 * Set the level that each new game starts on. Call it before
 * magnetoids_run. Without it, games start on level 1.
 *
 * \param[in] state The game.
 * \param[in] level The level as the game shows it: 1 to 3 for the demo, or
 *                  1 to 999 for the full game, whose levels repeat after 20.
 *
 * \return 1 if the level is set, or 0 if it is out of range.
 */
int magnetoids_start_level(magstate_t *state, long level);

/**
 * Run the game until the player quits (Escape on the title screen).
 *
 * \param[in] state The game.
 */
void magnetoids_run(magstate_t *state);

/**
 * The pixels of the bank on show: 320 x 256 bytes, one byte a pixel, in
 * the VIDC1 default 256-colour palette.
 */
const u8 *magnetoids_display(const magstate_t *state);

/**
 * Convert a pixel byte to RGB: 0x00RRGGBB in the VIDC1 default palette.
 *
 * The byte holds the bits B3 G3 G2 R3 B2 R2 T1 T0. Each 4-bit gun is its two
 * high bits from the byte and the two tint bits.
 */
u32 magnetoids_palette(u8 pixel);

#endif /* MAGNETOIDS_H */
