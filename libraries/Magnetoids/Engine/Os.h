/**
 * Os.h
 *
 * This file is part of "Magnetoids in C".
 *
 * The RISC OS calls that the game makes, on top of the host.
 *
 * Each function has the SWI's name and takes its registers. Only the
 * reason codes that the game uses are supported.
 *
 * The original game was written by Frank Föhl, with music by Thomas Mohr,
 * and published by Oregan Developments in 1994.
 * The recreated version is copyright (c) 2026 David Thomas.
 */

#ifndef MAGNETOIDS_OS_H
#define MAGNETOIDS_OS_H

#include "C99/Types.h"

#include "State.h"

/** OS_WriteC: send a byte to the VDU drivers. Only VDU 22 has an effect. */
void os_writec(magstate_t *state, u8 r0_char);

/** OS_Write0: print the zero-terminated string at r0. */
void os_write0(magstate_t *state, u32 r0_string);

/** OS_RemoveCursors */
void os_remove_cursors(magstate_t *state);

/**
 * OS_Byte
 *
 * \param[in]     r0 Reason: &13 vsync, &70/&71 banks, &81 INKEY, &C8.
 * \param[in,out] r1 First argument and result.
 * \param[in,out] r2 Second argument and result.
 */
void os_byte(magstate_t *state, u32 r0, u32 *r1, u32 *r2);

/**
 * OS_Byte &91: read a character from a buffer
 *
 * Conv: the host's read_key gives the keyboard buffer. The result says
 * whether the buffer is empty as the carry flag does on RISC OS.
 *
 * \param[in]  r1 Buffer number: 0 for the keyboard.
 * \param[out] r2 The character, when there is one.
 * \return 1 (C set) if the buffer is empty, 0 if r2 holds a character.
 */
int os_byte_read_buffer(magstate_t *state, u32 r1, u32 *r2);

/**
 * OS_Word
 *
 * \param[in] r0 Reason: 3 read, 4 write the interval timer; &15 mouse.
 * \param[in] r1 Address of the parameter block.
 */
void os_word(magstate_t *state, u32 r0, u32 r1);

/**
 * OS_ReadVduVariables: read the variables listed at r0 (ending -1) into r1.
 * Only &94 ScreenStart and &95 DisplayStart are supported.
 */
void os_read_vdu_variables(magstate_t *state, u32 r0, u32 r1);

/** OS_ReadDynamicArea: return the size of area r0 (2 = screen) in r1. */
u32 os_read_dynamic_area(magstate_t *state, u32 r0);

/**
 * OS_BinaryToDecimal: write r0 in decimal at r1, at most r2 characters,
 * with no terminator.
 *
 * \return The number of characters written (r2 on exit).
 */
u32 os_binary_to_decimal(magstate_t *state, s32 r0, u32 r1, u32 r2);

/* ----------------------------------------------------------------------- */

/**
 * Read a byte from the joystick interface at JOYSTICK_BASE.
 *
 * Conv: no host has the interface. Its registers read as &FF, as an empty
 * slot does, so joystick_probe finds no joystick.
 */
u8 joystick_io_read(magstate_t *state, u32 addr);

/** Write a byte or word to the joystick interface. Writes are ignored. */
void joystick_io_write(magstate_t *state, u32 addr, u32 value);

#endif /* MAGNETOIDS_OS_H */
