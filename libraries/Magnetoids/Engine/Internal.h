/**
 * Internal.h
 *
 * This file is part of "Magnetoids in C".
 *
 * Declarations shared by the engine's files.
 *
 * The original game was written by Frank Föhl, with music by Thomas Mohr,
 * and published by Oregan Developments in 1994.
 * The recreated version is copyright (c) 2026 David Thomas.
 */

#ifndef MAGNETOIDS_INTERNAL_H
#define MAGNETOIDS_INTERNAL_H

#include "C99/Types.h"

#include "State.h"

/* ----------------------------------------------------------------------- */

/** The end marker of the game's lists. */
#define END_MARKER 0x80000000u

/* Object record fields. See "3D objects" in docs/formats.md. */
#define obj_TYPE     0x18u /* byte: object type */
#define obj_ACTIVE   0x19u /* byte: 0 = inactive */
#define obj_SHIELD   0x24u /* shield strength; below 0 destroys the object */
#define obj_STRENGTH 0x28u /* shield strength at the start */
#define obj_THRUST_E 0x4Cu /* thrust exponent: thrust = +&48 x 2^-this */
#define obj_VELOCITY 0x50u /* three floats */
#define obj_POSITION 0x68u /* three floats: x, y, z */
#define obj_PITCH    0x80u /* turn rates */
#define obj_ROLL     0x84u
#define obj_YAW      0x88u
#define obj_MATRIX   0x8Cu /* 3 x 3 floats, a row of three at a time */

/* ----------------------------------------------------------------------- */

/* The embedded music player, DSymphonyPlayer (&49E70). */

/** $4A20C: DSym_Init */
void dsym_init(magstate_t *state);

/** $4A298: DSym_Final */
void dsym_final(magstate_t *state);

/**
 * $49E9C: Call the player's SWI handler.
 *
 * \param[in] r11_swi The SWI's offset in the player's SWI table. (was r11)
 * \param[in] r0      First argument. (was r0)
 * \param[in] r1      Second argument. (was r1)
 * \param[in] r2      Third argument. (was r2)
 */
void dsym_call(magstate_t *state, int r11_swi, u32 r0, u32 r1, u32 r2);

/**
 * $4E63C: DSym_PlayInstrPacked, which takes more registers than dsym_call
 * passes.
 *
 * \param[in] r0_voice The voice, 0 to 7. (was r0)
 * \param[in] r1_note  A packed note word: sample, pitch, volume and effect
 *                     fields. (was r1)
 * \param[in] r5_param The effect parameter. (was r5)
 * \param[in] r6_wait  If not 0, first wait until the voice's previous note
 *                     has started. (was r6)
 */
void dsym_play_instr_packed(magstate_t *state,
                            u32         r0_voice,
                            u32         r1_note,
                            u32         r5_param,
                            u32         r6_wait);

/**
 * Conv: the port's stand-in for the sound interrupt. Fill buffers and give
 * them to the host until it has about 80 ms of sound queued. Os.c calls
 * this at each vertical sync.
 */
void dsym_pump(magstate_t *state);

/** Offsets in the player's SWI table. */
enum
{
  DSym_RestartSong     = 0x01,
  DSym_Vol             = 0x02,
  DSym_Stereo          = 0x03,
  DSym_PlayInstrPacked = 0x05,
  DSym_FlushOutput     = 0x08,
  DSym_TuneControl     = 0x0D,
  DSym_Pause           = 0x0E,
  DSym_Voices          = 0x0F,
  DSym_SampleRate      = 0x17,
  DSym_Configure       = 0x18,
  DSym_PlaySingle      = 0x1B
};

#endif /* MAGNETOIDS_INTERNAL_H */
