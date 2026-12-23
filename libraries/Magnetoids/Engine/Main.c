/**
 * Main.c
 *
 * This file is part of "Magnetoids in C".
 *
 * This project recreates the Acorn Archimedes demo of the 3D shoot-'em-up
 * "Magnetoids" in portable C code. It is free software provided without
 * warranty in the interests of education and software preservation.
 *
 * The original game was written by Frank Föhl, with music by Thomas Mohr,
 * and published by Oregan Developments in 1994.
 * The recreated version is copyright (c) 2026 David Thomas.
 */

/* Notes
 *
 * This is a conversion to C of the ARM code in Proggy. Each function is a
 * routine or a section of the disassembly in proggy.s, in the same order,
 * with the routine's address at the head of its prologue.
 *
 * The game's data is not part of this project. It is read at run time from
 * the user's unchanged copy of Proggy into state->ram, at the address where
 * the original loads it. The C keeps the original addresses: a pointer in
 * the game is a u32 ARM address, read and written through Memory.h. Field
 * names come from names.txt by way of Workspace.h. This keeps the C close
 * to the disassembly, so that each can be checked against the other.
 *
 * Locals that stand for registers are named after the register and what it
 * holds, for example r0_flash.
 *
 * The game code does not call or return between its main sections: it
 * branches from one to the next. Each section here returns the section to
 * run next, and magnetoids_run dispatches them. Routines that the original
 * calls with BL are plain C functions.
 *
 * "Conv:" comments mark the places where the C differs from the original.
 * C++ comments are used for commentary that is not yet final.
 */

#include <stddef.h>

#include "C99/Types.h"

#include "Float.h"
#include "Internal.h"
#include "Memory.h"
#include "Os.h"
#include "State.h"
#include "Workspace.h"

/* ----------------------------------------------------------------------- */

/** The main sections of the game code. */
typedef enum section
{
  section_MAIN_LOOP,
  section_PLAY_STATE,
  section_PLAYER_DEAD_CHECK,
  section_RESPAWN,
  section_SPAWN_WAVE,
  section_CAMERA_UPDATE,
  section_PLAYER_INPUT,
  section_FIRE,
  section_SPECIAL_LAUNCH,
  section_MOVE_OBJECTS,
  section_OBJECT_TURN,
  section_OBJECT_NORMALISE,
  section_OBJECT_DEAD_CHECK,
  section_DEBRIS_GONE,
  section_ROCK_SPLIT,
  section_ROCK_SPLIT_SMALL,
  section_ROCK_SPLIT_FOUR,
  section_MAKE_DEBRIS,
  section_MAKE_DROP,
  section_OBJECT_REMOVE,
  section_OBJECT_ALIVE,
  section_COLLIDE_ENEMIES,
  section_COLLIDE_ROCKS,
  section_STEER,
  section_OBJECT_DRAW,
  section_NEXT_OBJECT,
  section_DRAW_SCENE,
  section_NAME_ENTRY, /* nothing goes here: see name_entry */
  section_FRAME_END,
  section_QUIT
}
section_t;

static void      start(magstate_t *state);
static section_t main_loop(magstate_t *state);
static section_t play_state(magstate_t *state);
static section_t player_dead_check(magstate_t *state);
static section_t respawn(magstate_t *state);
static section_t spawn_wave(magstate_t *state);
static section_t camera_update(magstate_t *state);
static section_t player_input(magstate_t *state);
static section_t fire(magstate_t *state);
static section_t special_launch(magstate_t *state);
static section_t move_objects(magstate_t *state);
static section_t object_turn(magstate_t *state);
static section_t object_normalise(magstate_t *state);
static section_t object_dead_check(magstate_t *state);
static section_t debris_gone(magstate_t *state);
static section_t rock_split(magstate_t *state);
static section_t rock_split_small(magstate_t *state);
static section_t rock_split_four(magstate_t *state);
static section_t make_debris(magstate_t *state);
static section_t make_drop(magstate_t *state);
static int       inkey(magstate_t *state, u32 r1_key);
static section_t object_remove(magstate_t *state);
static section_t object_alive(magstate_t *state);
static section_t collide_enemies(magstate_t *state);
static section_t collide_rocks(magstate_t *state);
static section_t steer(magstate_t *state);
static section_t object_draw(magstate_t *state);
static section_t next_object(magstate_t *state);
static section_t draw_scene(magstate_t *state);
static section_t name_entry(magstate_t *state);
static void      high_score_screen(magstate_t *state);
static section_t frame_end(magstate_t *state);
static void      quit(magstate_t *state);
static void      joystick_probe(magstate_t *state);
static u32       joystick_read(magstate_t *state);

/* ----------------------------------------------------------------------- */

/**
 * Add an object to the end of an object list.
 *
 * Conv: the original inlines this at each place: it walks to the end
 * marker, writes the object over it and writes the end marker after it.
 * Like the original, it does not check the list's room.
 *
 * \param[in] state  The game.
 * \param[in] list   Address of the list's first entry.
 * \param[in] object Address of the object's record.
 */
static void list_append(magstate_t *state, u32 list, u32 object)
{
  while (ldr(state, list) != END_MARKER)
    list += 4;
  str(state, list, object);
  str(state, list + 4, END_MARKER);
}

/* ----------------------------------------------------------------------- */

/**
 * $825C: Start-up
 *
 * Selects mode 13 with two banks, sets up the mouse and removes the cursors.
 * Probes for the joystick and reads the screen address. Relocates the object
 * table, times the CPU to tell an ARM2 from an ARM3, then sets up the ship
 * and starts the music player.
 */
static void start(magstate_t *state)
{
  u32 r1_block;   /* parameter block (was r1) */
  u32 r1;         /* OS_Byte argument (was r1) */
  u32 r2;         /* OS_Byte argument (was r2) */
  u32 lr_entry;   /* object table entry (was lr) */
  u32 r0_object;  /* object address (was r0) */
  s32 r2_elapsed; /* centiseconds the count took (was r2) */
  int arm3;       /* the CPU is an ARM3 (was flags) */
  int i;          /* loop counter */

  /* Conv: the original saves sp and lr in ws.saved_sp for quit to return
   * with. In C, quit returns to magnetoids_run. */

  /* VDU 22,15 then VDU 22,&8D: mode 13 with the shadow bank. */
  os_writec(state, 22);
  os_writec(state, 15);
  os_writec(state, 22);
  os_writec(state, 0x8D);

  /* Set the mouse's bounding box, then its multipliers to 3. */
  os_word(state, 0x15, WS + ws_osword_block);
  r1_block = WS + ws_scratch;
  strb(state, r1_block + 0, 2);
  strb(state, r1_block + 1, 3);
  strb(state, r1_block + 2, 3);
  os_word(state, 0x15, r1_block);
  os_remove_cursors(state);

  joystick_probe(state);

  /* Read DisplayStart: the game draws its first frame there. */
  str_ws(scratch, 0x95);
  str_ws(scratch + 4, 0xFFFFFFFFu);
  os_read_vdu_variables(state, WS + ws_scratch, WS + ws_scratch + 8);
  str_ws(screen, ldr_ws(scratch + 8));

  /* Screen memory size, then OS_Byte &C8: Escape on, BREAK clears memory. */
  str_ws(screen_size, os_read_dynamic_area(state, 2));
  r1 = 2;
  r2 = 0;
  os_byte(state, 0xC8, &r1, &r2);

  /* Relocate the object table: add the program's start address to each
   * entry up to the end marker. */
  for (lr_entry = WS + ws_objects;
       (r0_object = ldr(state, lr_entry)) != END_MARKER;
       lr_entry += 4)
    str(state, lr_entry, r0_object + BASE);

  /* Time the CPU: set the interval timer to 0, count down from &80000 and
   * read the timer. More than &F centiseconds means an ARM2. */
  str_ws(scratch, 0);
  str_ws(scratch + 4, 0);
  os_word(state, 4, WS + ws_scratch);
  /* Conv: the count-down loop is left out. A host takes no measurable
   * time over it, so the game always takes it for an ARM3. */
  os_word(state, 3, WS + ws_scratch);
  r2_elapsed = (s32) ldr_ws(scratch);
  arm3       = r2_elapsed <= 0xF;
  str_ws(is_arm3, arm3);
  os_write0(state, arm3 ? WS + ws_arm3_text : WS + ws_arm2_text);

  if (!arm3)
  {
    /* ARM2 only: write end markers into two lists, so that less is
     * drawn. */
    for (i = 0; i < 4; i++)
    {
      str_ws(detail_a + i * 4, END_MARKER);
      str_ws(detail_b + i * 4, END_MARKER);
    }
  }

  /* Pause so that the message can be read, longer on an ARM3.
   * Conv: the original counts down from &80000 (ARM2) or &800000 (ARM3),
   * about 0.26 s at 8 MHz or 1.3 s at 25 MHz. Wait for that many vertical
   * syncs instead. */
  for (i = arm3 ? 65 : 13; i > 0; i--)
    state->host.vsync(state->host.opaque);

  /* The active list holds only the ship. Set the ship's turn rates, type
   * &30 and strength; its position and velocity are 1.0 in each axis. */
  r0_object = ldr_ws(objects);
  str_ws(active, r0_object);
  str_ws(active_end, END_MARKER);
  str_ws(view_z, (u32) -100);
  str(state, r0_object + obj_PITCH, 0x10);
  str(state, r0_object + obj_YAW, 8);
  strb(state, r0_object + obj_TYPE, 0x30);
  str(state, r0_object + obj_SHIELD, ldr(state, r0_object + obj_STRENGTH));
  for (i = 0; i < 3; i++)
  {
    /* 1.0 is (&8000, &F): &8000 x 2^-15. */
    str(state, r0_object + obj_POSITION + i * 8 + 0, 0x8000);
    str(state, r0_object + obj_POSITION + i * 8 + 4, 0xF);
  }
  for (i = 0; i < 3; i++)
  {
    str(state, r0_object + obj_VELOCITY + i * 8 + 0, 0x8000);
    str(state, r0_object + obj_VELOCITY + i * 8 + 4, 0xF);
  }

  /* Make face_list empty. */
  str_ws(face_list, WS + ws_face_store);
  str_ws(face_store, END_MARKER);
  str_ws(face_store + 4, END_MARKER);

  /* Start the music player and the song. */
  dsym_init(state);
  dsym_call(state, DSym_RestartSong, 0, 0, 0);
}

/**
 * $8444: Main loop, once a frame
 *
 * Steps the flash index towards 0 and clears the screen with the colour
 * word from flash_colours. Advances the random number generator and moves
 * the music volume towards its target. Then goes on to play_state.
 *
 * \return The next section: play_state.
 */
static section_t main_loop(magstate_t *state)
{
  u32 sp_screen; /* screen address (was sp) */
  s32 r0_flash;  /* flash index (was r0) */
  u32 r0_colour; /* colour word (was r0..r11) */
  u32 r0_rng;    /* random number state (was r0) */
  s32 r0_volume; /* music volume (was r0) */
  s32 r1_target; /* target volume (was r1) */
  s32 r2_step;   /* volume step (was r2) */
  u32 i;         /* loop counter (was lr) */

  sp_screen = ldr_ws(screen);
  r0_flash  = (s32) ldr_ws(flash);
  if (r0_flash > 0)
  {
    r0_flash--;
    str_ws(flash, (u32) r0_flash);
  }
  else if (r0_flash < 0)
  {
    r0_flash++;
    str_ws(flash, (u32) r0_flash);
  }
  r0_colour = ldr(state, WS + ws_flash_colours + (u32) r0_flash * 4);

  /* Conv: the original clears the 81,920 bytes of the screen with 37 passes
   * of 46 unrolled STMs of 12 registers, then five more. */
  for (i = 0; i < BANK_SIZE; i += 4)
    str(state, sp_screen + i, r0_colour);

  /* Clear the per-frame values; step the random number generator (a shift
   * register: shift left, EOR rng_taps when a 1 falls out). */
  str_ws(move_index, 0);
  str_ws(move_list, 0);
  r0_rng = ldr_ws(rng);
  if (r0_rng & 0x80000000u)
    r0_rng = (r0_rng << 1) ^ ldr_ws(rng_taps);
  else
    r0_rng <<= 1;
  str_ws(rng, r0_rng);

  /* Move the volume one step towards volume_target: 2 a frame on an ARM2,
   * 1 on an ARM3 (an ARM3 runs more frames a second). */
  r0_volume = (s32) ldr_ws(volume);
  r1_target = (s32) ldr_ws(volume_target);
  if (r0_volume != r1_target)
  {
    r2_step = (s32) (ldr_ws(is_arm3) ^ 1) + 1;
    if (r0_volume > r1_target)
      r0_volume -= r2_step;
    else
      r0_volume += r2_step;
    str_ws(volume, (u32) r0_volume);
    dsym_call(state, DSym_Vol, (u32) r0_volume, (u32) r1_target, 0);
  }

  return section_PLAY_STATE;
}

/**
 * $85C4: Playing (game_state 1)
 *
 * When the rock and enemy lists are empty, the level's spawn list is done
 * and the countdown has run out, starts the next level. Writes the level
 * number as text, shows it for &32 frames and plays the level music: song
 * positions 26 to 32 once. Levels 2, 13, 15 and 17 play other positions;
 * those for 13, 15 and 17 are past the end of the demo's song, so these
 * levels are silent.
 *
 * \return The next section: camera_update when not playing, else
 *         player_dead_check.
 */
static section_t play_state(magstate_t *state)
{
  s32 r0_countdown; /* countdown less 1 (was r0) */
  u32 r0_level;     /* level number (was r0) */
  u32 r1_text;      /* level_text (was r1) */
  u32 r2_length;    /* characters written (was r2) */

  if (ldr_ws(game_state) != 1)
    return section_CAMERA_UPDATE;
  if (ldr_ws(rocks) != END_MARKER)
    return section_PLAYER_DEAD_CHECK;
  if (ldr_ws(enemies) != END_MARKER)
    return section_PLAYER_DEAD_CHECK;
  if ((s32) ldr_ws(wave_pos) < 0x10)
    return section_PLAYER_DEAD_CHECK;
  r0_countdown = (s32) ldr_ws(countdown) - 1;
  if (r0_countdown >= 0)
  {
    str_ws(countdown, (u32) r0_countdown);
    return section_PLAYER_DEAD_CHECK;
  }
  str_ws(countdown, 0x50);
  str_ws(spawn_timer, 0x3C);
  r0_level = ldr_ws(level) + 1;
  str_ws(level, r0_level);

  /* Next level: write its number (level + 1) as text into level_text,
   * show message 0 (the level) for &32 frames and go to entry 0. */
  r1_text = WS + ws_level_text;
  str(state, r1_text, 0xFFFFFFFFu);
  r2_length = os_binary_to_decimal(state, (s32) r0_level + 1, r1_text, 3);
  (void) r2_length;
  str_ws(message, 0);
  str_ws(message_time, 0x32);
  str_ws(wave_pos, 0);

  /* Start the wave at entry 0. Tune control 0, then play song positions
   * &1A to &40 once (r2 = -1): positions 26 to 32 of the song; the B
   * effect at the end of 32 goes back to the start of the range, which
   * stops the song. Stereo 0. */
  dsym_call(state, DSym_TuneControl, 0, 0, 0);
  dsym_call(state, DSym_PlaySingle, FULL ? 0x40 : 0x1A, 0x40, 0xFFFFFFFFu);
  dsym_call(state, DSym_Stereo, 0, 0, 0);

  /* Levels 2, 13, 15 and 17 play other positions instead, looping
   * (r2 = 0). The full game plays position &40 once, and loops &38-&3C on
   * level 6 in place of &1C-&20 on level 2. Conv: the original tests r0 after each call, which then
   * holds the start position just played (&1C, &36, &2F), so no later
   * test can match: the same as else-if. */
  r0_level = ldr_ws(level);
  if (r0_level == (FULL ? 6 : 2))
    dsym_call(state, DSym_PlaySingle, FULL ? 0x38 : 0x1C, FULL ? 0x3C : 0x20,
              0);
  else if (r0_level == 0xD)
    dsym_call(state, DSym_PlaySingle, 0x36, 0x37, 0);
  else if (r0_level == 0xF)
    dsym_call(state, DSym_PlaySingle, 0x2F, 0x32, 0);
  else if (r0_level == 0x11)
    dsym_call(state, DSym_PlaySingle, 0x34, 0x35, 0);

  return section_PLAYER_DEAD_CHECK;
}

/**
 * $A4AC: Skip levels (full game)
 *
 * With the cheat on, Page Up (INKEY -64) moves on a level and Page Down
 * (INKEY -79) goes back one, each once its key is released: level += 0 or
 * -2 (at least -1), then the wave ends, the rocks go and each enemy's
 * strength becomes -1, so the next frame starts level + 1.
 *
 * Conv: the original spins on INKEY until the key is released, while the
 * keyboard interrupt updates it; here each pass waits for a vertical sync
 * so that the host can read the keys.
 */
static void level_skip(magstate_t *state)
{
  s32 r4_step;  /* the change to the level (was r4) */
  s32 r0_level; /* the new level (was r0) */
  u32 sp_entry; /* list entry (was sp) */
  u32 r9_object;/* object (was r9) */
  u32 r1;
  u32 r2;

  if (ldr_ws(cheat) != 1)
    return;
  r4_step = (s32) 0x80000000u;
  while (inkey(state, 0xFFFFFFC0u)) /* INKEY -64: Page Up */
  {
    r4_step = 0;
    os_byte(state, 0x13, &r1, &r2);
  }
  while (inkey(state, 0xFFFFFFB1u)) /* INKEY -79: Page Down */
  {
    r4_step = -2;
    os_byte(state, 0x13, &r1, &r2);
  }
  if (r4_step == (s32) 0x80000000u)
    return;

  r0_level = (s32) ldr_ws(level) + r4_step;
  if (r0_level < -1)
    r0_level = -1;
  str_ws(level, (u32) r0_level);
  str_ws(wave_pos, 0x10);
  str_ws(spawn_timer, 2);
  sp_entry = WS + ws_rocks;
  while ((r9_object = ldr(state, sp_entry)) != END_MARKER)
  {
    strb(state, r9_object + obj_ACTIVE, 0);
    sp_entry += 4;
  }
  str_ws(rocks, END_MARKER);
  sp_entry = WS + ws_enemies;
  while ((r9_object = ldr(state, sp_entry)) != END_MARKER)
  {
    str(state, r9_object + obj_SHIELD, 0xFFFFFFFFu);
    sp_entry += 4;
  }
}

/**
 * $A6B4: Game over in the full game: a new high score?
 *
 * A score above hiscore_3 enters the table: the lower rows (scores and
 * 32-byte text lines in credits_text) move down, the new row is blanked
 * with the "<" cursor first (name_buffer) and score_text goes after the
 * name, one place further right for each digit fewer than 100000 and
 * 10000. Then name entry (game_state 2): a slow camera, the ship spinning
 * and objects[8] (the Earth) at the ship's position, turning. Without a
 * high score, the title music plays again (positions 0 to &30).
 *
 * \param[in] state   The game.
 * \param[in] r8_ship The ship, objects[0]. (was r8)
 */
static void high_score(magstate_t *state, u32 r8_ship)
{
  u32 r0_score; /* score (was r0) */
  u32 r1_high;  /* a high score (was r1) */
  u32 r5_row;   /* the new row's text line, less 4 (was r5) */
  u32 r9_earth; /* objects[8] (was r9) */
  u32 r1;
  u32 r2;
  int i;

  r0_score = ldr_ws(score);
  if ((s32) r0_score <= (s32) ldr_ws(hiscore_3))
  {
    str_ws(spawn_timer, 2);
    dsym_call(state, DSym_PlaySingle, 0, 0x30, 0);
    return;
  }

  /* Move the rows below the new score down one. */
  str_ws(hiscore_3, r0_score);
  r5_row  = WS + ws_credits_text + 0xC0;
  r1_high = ldr_ws(hiscore_2);
  if ((s32) r0_score > (s32) r1_high)
  {
    str_ws(hiscore_3, r1_high);
    str_ws(hiscore_2, r0_score);
    for (i = 0; i < 24; i += 4)
      str(state, WS + ws_credits_text + 0xC4 + (u32) i,
          ldr(state, WS + ws_credits_text + 0xA4 + (u32) i));
    r5_row  = WS + ws_credits_text + 0xA0;
    r1_high = ldr_ws(hiscore_1);
    if ((s32) r0_score > (s32) r1_high)
    {
      str_ws(hiscore_2, r1_high);
      str_ws(hiscore_1, r0_score);
      for (i = 0; i < 24; i += 4)
        str(state, WS + ws_credits_text + 0xA4 + (u32) i,
            ldr(state, WS + ws_credits_text + 0x84 + (u32) i));
      r5_row = WS + ws_credits_text + 0x80;
    }
  }

  /* The new row: 20 spaces with "<" first, then the score. */
  r5_row += 4;
  for (i = 0; i < 20; i += 4)
    str(state, r5_row + (u32) i, 0x20202020u);
  strb(state, r5_row, 0x3C);
  str_ws(name_buffer, r5_row);
  r5_row += 0xA;
  if ((s32) r0_score < 100000)
    r5_row++;
  if ((s32) r0_score < 10000)
    r5_row++;
  for (i = 0; i < 8; i++)
    strb(state, r5_row + (u32) i, ldrb(state, WS + ws_score_text + (u32) i));

  /* Name entry: flush the keyboard buffer (OS_Byte &15). */
  str_ws(game_state, 2);
  str_ws(name_pos, 0);
  r1 = 0;
  r2 = 0;
  os_byte(state, 0x15, &r1, &r2);
  str_ws(view_z, 0x500);
  str_ws(view_z_rate, 0);
  str_ws(view_y, (u32) ~0xA00u);
  str(state, r8_ship + obj_ROLL,
      (s32) ror(ldr_ws(rng), 7) >= 0 ? 0x10u : (u32) ~0x10u);
  str(state, r8_ship + obj_YAW, 0);
  str(state, r8_ship + obj_PITCH, 0);

  /* objects[8] becomes active at the ship's position, at full strength
   * and turning (+&84 &18, +&80 6). */
  r9_earth = ldr(state, WS + ws_objects + 0x20);
  strb(state, r9_earth + obj_ACTIVE, 1);
  list_append(state, WS + ws_active, r9_earth);
  str(state, r9_earth + obj_SHIELD, ldr(state, r9_earth + obj_STRENGTH));
  str(state, r9_earth + obj_ROLL, 0x18);
  str(state, r9_earth + obj_PITCH, 6);
  for (i = 0; i < 24; i += 4)
    str(state, r9_earth + obj_POSITION + (u32) i,
        ldr(state, r8_ship + obj_POSITION + (u32) i));
}

/**
 * $8710: Is the player's ship destroyed?
 *
 * If the ship is not active, fades the music and waits for the countdown,
 * then takes a life. With no lives left, shows the game-over message,
 * waits for the music to fade out and goes back to the title screen with
 * the title music. Otherwise respawns the ship.
 *
 * \return The next section: spawn_wave, or respawn when a life is lost.
 */
static section_t player_dead_check(magstate_t *state)
{
  u32 r8_ship;      /* the player's ship (was r8) */
  s32 r4_lives;     /* lives (was r4) */
  s32 r0_countdown; /* countdown less 1 (was r0) */
  s32 r0_lives;     /* lives less 1 (was r0) */
  u32 sp_entry;     /* list entry (was sp) */
  u32 r9_object;    /* object (was r9) */
  u32 r0_rng;       /* random number (was r0) */

  if (FULL)
    level_skip(state);

  r8_ship = ldr_ws(objects);
  if (ldrb(state, r8_ship + obj_ACTIVE) != 0)
    return section_SPAWN_WAVE;

  /* With no lives left, show the game-over message and fade the music. */
  r4_lives = (s32) ldr_ws(lives);
  if (r4_lives <= 0)
  {
    str_ws(message, 4);
    str_ws(message_time, 0x46);
    str_ws(volume_target, 2);
  }

  /* Wait for the countdown; the music fades to volume &2C meanwhile. */
  r0_countdown = (s32) ldr_ws(countdown) - 1;
  if (r0_countdown >= 0)
  {
    str_ws(volume_target, 0x2C);
    str_ws(countdown, (u32) r0_countdown);
    return section_SPAWN_WAVE;
  }
  /* With no lives left, also wait for the music to fade to 2. */
  if (r4_lives <= 0 && ldr_ws(volume) != 2)
    return section_SPAWN_WAVE;

  /* Lose a life. With lives left, respawn. */
  str_ws(countdown, 0x50);
  str(state, r8_ship + obj_PITCH, 0);
  str(state, r8_ship + obj_YAW, 0);
  r0_lives = (s32) ldr_ws(lives) - 1;
  str_ws(lives, (u32) r0_lives);
  if (r0_lives >= 0)
    return section_RESPAWN;

  /* Game over: back to the title screen. Remove the rocks and set the
   * strength of each object in enemies to -1. */
  str_ws(game_state, 0);
  sp_entry = WS + ws_rocks;
  while ((r9_object = ldr(state, sp_entry)) != END_MARKER)
  {
    strb(state, r9_object + obj_ACTIVE, 0);
    sp_entry += 4;
  }
  str_ws(rocks, END_MARKER);
  sp_entry = WS + ws_enemies;
  while ((r9_object = ldr(state, sp_entry)) != END_MARKER)
  {
    str(state, r9_object + obj_SHIELD, 0xFFFFFFFFu);
    sp_entry += 4;
  }

  /* Give the ship random turn rates, for the title screen view.
   * Conv: the original sets r0 to 7 first, then loads over it. */
  r0_rng = ldr_ws(rng);
  str(state, r8_ship + obj_PITCH, (u32) asr_reg((s32) r0_rng, 27));
  r0_rng = ror(r0_rng, 7);
  str(state, r8_ship + obj_YAW, (u32) asr_reg((s32) r0_rng, 27));
  str_ws(title_page, 0);
  str(state, r8_ship + obj_ROLL, 0);
  if (!FULL)
    str_ws(spawn_timer, 2);

  /* Title music: sample period &18 (24 µs), 8 voices, configure, stereo;
   * play song positions 0 to &30, looping (r2 = 0). The song's B 0 at the
   * end of position 22 loops it there, so the title tune is positions 0 to
   * 22. Fade the volume up to &40. The full game plays positions &18 to
   * &32 instead, and the title tune only when there is no new high
   * score. */
  dsym_call(state, DSym_SampleRate, 0x18, 0, 0);
  dsym_call(state, DSym_Voices, 8, 0, 0);
  dsym_call(state, DSym_Configure, 0, 0, 0);
  dsym_call(state, DSym_Stereo, 0, (u32) -127, 0);
  if (!FULL)
  {
    dsym_call(state, DSym_PlaySingle, 0, 0x30, 0);
    str_ws(volume_target, 0x40);
  }
  else
  {
    dsym_call(state, DSym_PlaySingle, 0x18, 0x32, 0);
    str_ws(volume_target, 0x40);
    high_score(state, r8_ship);
  }

  return section_RESPAWN;
}

/**
 * $886C: Respawn the player's ship
 *
 * Makes the ship active and adds it to the end of the active list, with
 * full strength, no specials and no power-ups. In play, moves the ship
 * 8192 along z and turns it round. Puts the mouse back at 0,0.
 *
 * \return The next section: spawn_wave.
 */
static section_t respawn(magstate_t *state)
{
  u32 r8_ship;  /* the player's ship (was r8) */
  u32 r10_addr; /* address in the ship's record (was r10) */
  s32 r0_m;     /* mantissa (was r0) */
  s32 r1_e;     /* exponent (was r1) */
  int row;      /* matrix row */
  int i;        /* loop counter */

  r8_ship = ldr_ws(objects);
  strb(state, r8_ship + obj_ACTIVE, 1);
  list_append(state, WS + ws_active, r8_ship);
  str(state, r8_ship + obj_SHIELD, ldr(state, r8_ship + obj_STRENGTH));
  // +&30 is 8 for ship 0 and 5 for ship 1: its meaning is not yet known.
  str(state, r8_ship + 0x30, ldr_ws(ship) == 0 ? 8 : 5);

  /* Thrust exponent &C, so thrust = +&48 x 2^-12. No specials and no
   * power-ups. The word store clears got_drone, got_thrust, got_rapid and
   * got_specials. */
  str(state, r8_ship + obj_THRUST_E, 0xC);
  str_ws(specials, 0);
  str_ws(got_drone, 0);
  strb_ws(got_life, 0);

  /* In play (not name entry): move the ship 8192 along z and turn it
   * round: negate the second and third rows of its matrix. */
  if (ldr_ws(game_state) != 2)
  {
    str_ws(view_z, (u32) -100);
    r10_addr = r8_ship + obj_POSITION + 0x10;
    r0_m     = (s32) ldr(state, r10_addr);
    r1_e     = (s32) ldr(state, r10_addr + 4);
    fadd(&r0_m, &r1_e, 0x8000, 2); /* + (&8000, 2): 8192 */
    str(state, r10_addr, (u32) r0_m);
    str(state, r10_addr + 4, (u32) r1_e);
    for (row = 1; row < 3; row++)
    {
      r10_addr = r8_ship + obj_MATRIX + (u32) row * 0x18;
      for (i = 0; i < 3; i++)
        str(state,
            r10_addr + (u32) i * 8,
            0u - ldr(state, r10_addr + (u32) i * 8));
    }
  }

  /* Put the mouse back at 0,0 (OS_Word &15,3). */
  str_ws(scratch, 3);
  str_ws(scratch + 4, 0);
  str_ws(scratch + 8, 0);
  os_word(state, 0x15, WS + ws_scratch);

  return section_SPAWN_WAVE;
}

/**
 * $89D0: Spawn the next entry of the level's spawn list
 *
 * Every &3C frames takes the next of the level's 16 spawn list entries
 * (levels above &13 repeat from 6). Finds a free object of the entry's type
 * and starts it at the ship's position, moved away along the ship's third
 * axis. Most types also take the ship's orientation, random turn rates and
 * a random velocity. Type 4 brings its escort of type 5 objects. Adds the
 * object to the rocks or enemies list and plays its arrival phrase.
 *
 * \return The next section: camera_update.
 */
static section_t spawn_wave(magstate_t *state)
{
  s32 r0_timer;  /* spawn_timer less 1 (was r0) */
  s32 r0_pos;    /* wave_pos (was r0) */
  s32 r1_level;  /* level, then table offset (was r1) */
  u32 r0_entry;  /* spawn list entry (was r0) */
  u32 r3_type;   /* entry's object type (was r3) */
  u32 r2_byte2;  /* entry's byte 2 (was r2) */
  u32 r8_ship;   /* the player's ship (was r8) */
  u32 sp_entry;  /* object list entry (was sp) */
  u32 r9_object; /* the new object (was r9) */
  u32 r0_type;   /* object type (was r0) */
  int i;         /* loop counter */
  u32 r3_rate;   /* offset of the second turn rate (was r3) */
  u32 r0_rng;    /* random number (was r0) */
  s32 r4_m;      /* velocity mantissa (was r4) */
  s32 r5_e;      /* velocity exponent (was r5) */
  s32 lr_e;      /* distance exponent (was lr) */
  s32 r0_m;      /* mantissa (was r0) */
  s32 r1_e;      /* exponent (was r1) */
  s32 r2_m;      /* mantissa (was r2) */
  s32 r3_e;      /* exponent (was r3) */
  u32 r8_escort; /* escort object (was r8) */
  u32 r5_phrase; /* arrival song position (was r5) */

  r0_timer = (s32) ldr_ws(spawn_timer) - 1;
  str_ws(spawn_timer, (u32) r0_timer);
  if (r0_timer >= 0)
    return section_CAMERA_UPDATE;
  str_ws(spawn_timer, 0x3C);
  r0_pos = (s32) ldr_ws(wave_pos);
  if (r0_pos >= 0x10)
    return section_CAMERA_UPDATE;
  r0_pos++;
  str_ws(wave_pos, (u32) r0_pos);

  /* Levels above &13 repeat from 6: take &E off until below &14.
   * Conv: the original tests the level before each subtraction, so &14
   * itself also loses &E, once, to 6. */
  r1_level = (s32) ldr_ws(level);
  while (r1_level > 0x14)
    r1_level -= 0xE;
  if (r1_level == 0x14)
    r1_level -= 0xE;
  r1_level = (r1_level << 6) + (r0_pos << 2);
  r0_entry = ldr(state, WS + ws_spawn_table + (u32) r1_level);
  r3_type  = r0_entry & 0xFF;
  if (r3_type == 0xFF)
    return section_CAMERA_UPDATE;
  r2_byte2 = (r0_entry >> 16) & 0xFF;

  /* Find an inactive object (+&19 = 0) of the entry's type (+&18) in the
   * object table; give it the entry's byte 2 in +&1F. */
  sp_entry = WS + ws_objects;
  r8_ship  = ldr(state, sp_entry);
  for (;;)
  {
    r9_object = ldr(state, sp_entry);
    sp_entry += 4;
    if (r9_object == END_MARKER)
      return section_CAMERA_UPDATE;
    if (ldrb(state, r9_object + obj_ACTIVE) != 0)
      continue;
    r0_type = ldrb(state, r9_object + obj_TYPE);
    if (r0_type == r3_type)
      break;
  }
  strb(state, r9_object + 0x1F, (u8) r2_byte2);

  /* Most types also take the ship's orientation, random turn rates and a
   * random velocity. Types 3, 4 and 6 do not. */
  if (r0_type != 4 && r0_type != 6 && r0_type != 3)
  {
    for (i = 0; i < 18; i++) /* &48 bytes */
      str(state,
          r9_object + obj_MATRIX + (u32) i * 4,
          ldr(state, r8_ship + obj_MATRIX + (u32) i * 4));

    /* Pitch from rng bits; the second rate is roll for type &18, else
     * yaw, and four times as large for type &18. The rng is not
     * stepped. */
    r3_rate = ldrb(state, r9_object + obj_TYPE) == 0x18 ? obj_ROLL : obj_YAW;
    r0_rng  = ror(ldr_ws(rng), 3);
    str(state, r9_object + obj_PITCH, (u32) asr_reg((s32) r0_rng, 26));
    r0_rng = ror(r0_rng, 3);
    str(state,
        r9_object + r3_rate,
        (u32) asr_reg((s32) r0_rng, r3_rate == obj_ROLL ? 24 : 26));

    /* Velocity (+&50): three random floats, +/-&8000 x 2^-(9..24): rng
     * bits 31-28 (after each rotate) give the exponent and bit 27 flips
     * the sign. Conv: quirk preserved: each flip negates the previous
     * axis's mantissa, so the signs accumulate. */
    r4_m   = 0x8000;
    r0_rng = ldr_ws(rng);
    for (i = 0; i < 3; i++)
    {
      r0_rng = ror(r0_rng, 3);
      r5_e   = (s32) (r0_rng >> 28);
      if (r0_rng & (1u << 27)) /* carry out of LSR #28 */
        r4_m = -r4_m;
      r5_e += 9;
      str(state, r9_object + obj_VELOCITY + (u32) i * 8, (u32) r4_m);
      str(state, r9_object + obj_VELOCITY + (u32) i * 8 + 4, (u32) r5_e);
    }
  }

  /* Copy the ship's position, then move the new object away from it along
   * the ship's third axis (+&BC): 32768 (&8000 x 2^0) for type 4, else 8192
   * (&8000 x 2^-2). Full strength.
   * Conv: the original also loads rng into r4 here and does not use it. */
  for (i = 0; i < 6; i++)
    str(state,
        r9_object + obj_POSITION + (u32) i * 4,
        ldr(state, r8_ship + obj_POSITION + (u32) i * 4));
  str(state, r9_object + obj_SHIELD, ldr(state, r9_object + obj_STRENGTH));
  lr_e = ldrb(state, r9_object + obj_TYPE) == 4 ? 0 : 2;
  for (i = 0; i < 3; i++)
  {
    r0_m = (s32) ldr(state, r8_ship + obj_MATRIX + 0x30 + (u32) i * 8);
    r1_e = (s32) ldr(state, r8_ship + obj_MATRIX + 0x30 + (u32) i * 8 + 4);
    r2_m = (s32) ldr(state, r9_object + obj_POSITION + (u32) i * 8);
    r3_e = (s32) ldr(state, r9_object + obj_POSITION + (u32) i * 8 + 4);
    fmulsp(&r0_m, &r1_e, 0x8000, lr_e);
    fadd(&r2_m, &r3_e, r0_m, r1_e);
    str(state, r9_object + obj_POSITION + (u32) i * 8, (u32) r2_m);
    str(state, r9_object + obj_POSITION + (u32) i * 8 + 4, (u32) r3_e);
  }

  /* Type 4 brings its escort: each free object of type 5 becomes active
   * at full strength, at the type 4 position plus its own stored position
   * (an offset), and joins the enemies list. */
  if (ldrb(state, r9_object + obj_TYPE) == 4)
  {
    sp_entry = WS + ws_objects;
    while ((r8_escort = ldr(state, sp_entry)) != END_MARKER)
    {
      sp_entry += 4;
      if (ldrb(state, r8_escort + obj_ACTIVE) != 0)
        continue;
      if (ldrb(state, r8_escort + obj_TYPE) != 5)
        continue;
      str(state, r8_escort + obj_SHIELD, ldr(state, r8_escort + obj_STRENGTH));
      for (i = 0; i < 3; i++)
      {
        r0_m = (s32) ldr(state, r8_escort + obj_POSITION + (u32) i * 8);
        r1_e = (s32) ldr(state, r8_escort + obj_POSITION + (u32) i * 8 + 4);
        fadd(&r0_m,
             &r1_e,
             (s32) ldr(state, r9_object + obj_POSITION + (u32) i * 8),
             (s32) ldr(state, r9_object + obj_POSITION + (u32) i * 8 + 4));
        str(state, r8_escort + obj_POSITION + (u32) i * 8, (u32) r0_m);
        str(state, r8_escort + obj_POSITION + (u32) i * 8 + 4, (u32) r1_e);
      }
      strb(state, r8_escort + obj_ACTIVE, 1);
      list_append(state, WS + ws_enemies, r8_escort);
    }
  }

  /* Activate the new object and add it to the end of its list: types
   * &10-&1F to rocks, all others to enemies. Play the arrival phrase, song
   * position &19 for a rock or &18 for another object, once (&3F or &3E
   * in the full game), except on levels 2, 13, 15 and 17 (7, 13, 15 and
   * 17 in the full game), which have their own music. */
  if ((ldrb(state, r9_object + obj_TYPE) >> 4) == 1)
  {
    sp_entry  = WS + ws_rocks;
    r5_phrase = FULL ? 0x3F : 0x19;
  }
  else
  {
    sp_entry  = WS + ws_enemies;
    r5_phrase = FULL ? 0x3E : 0x18;
  }
  strb(state, r9_object + obj_ACTIVE, 1);
  list_append(state, sp_entry, r9_object);
  r1_level = (s32) ldr_ws(level);
  if (r1_level == (FULL ? 6 : 2) || r1_level == 0xD || r1_level == 0xF || r1_level == 0x11)
    return section_CAMERA_UPDATE;
  dsym_call(state, DSym_PlaySingle, r5_phrase, r5_phrase, 0xFFFFFFFFu);

  return section_CAMERA_UPDATE;
}

/**
 * $90A8: Camera
 *
 * The camera lags the ship: keeps the ship's matrix in a ring of 2 (ARM2)
 * or 3 (ARM3) entries and views through the oldest one. Then moves the
 * camera distance.
 *
 * \return The next section: player_input.
 */
static section_t camera_update(magstate_t *state)
{
  u32 r8_ship;   /* the player's ship (was r8) */
  u32 r11_pos;   /* cam_ring_pos (was r11) */
  u32 lr_entry;  /* ring entry (was lr) */
  u32 r0_end;    /* size of the ring (was r0) */
  int i;         /* loop counter */
  s32 m;         /* mantissa */
  s32 e;         /* exponent */
  s32 r0_view_z; /* view_z (was r0) */
  s32 r1_rest;   /* view_z_rest (was r1) */
  s32 r2_rate;   /* view_z_rate (was r2) */

  /* Write the ship's matrix over the entry at cam_ring_pos and step on
   * to the next entry, which is then the oldest. */
  r8_ship  = ldr_ws(objects);
  r11_pos  = ldr_ws(cam_ring_pos);
  lr_entry = WS + ws_cam_ring + r11_pos;
  r11_pos += 0x48;
  r0_end   = ldr_ws(is_arm3) == 0 ? 0x90 : 0xD8;
  if ((s32) r11_pos >= (s32) r0_end)
    r11_pos = 0;
  str_ws(cam_ring_pos, r11_pos);
  for (i = 0; i < 18; i++) /* &48 bytes */
    str(state,
        lr_entry + (u32) i * 4,
        ldr(state, r8_ship + obj_MATRIX + (u32) i * 4));

  /* Turn the oldest matrix into integers (m >> (e - 15), so 1.0 = &8000)
   * into ws.camera; the first two rows are negated.
   * Conv: an exponent below 15 makes a negative shift, whose bottom byte
   * the ARM takes as 32 or more: the element becomes 0 or -1. */
  lr_entry = WS + ws_cam_ring + r11_pos;
  for (i = 0; i < 9; i++)
  {
    m = (s32) ldr(state, lr_entry + (u32) i * 8);
    e = (s32) ldr(state, lr_entry + (u32) i * 8 + 4);
    m = asr_reg(m, (u32) (e - 0xF));
    if (i < 6)
      m = (s32) (0u - (u32) m); /* RSB: wraps as on the ARM */
    str(state, WS + ws_camera + (u32) i * 4, (u32) m);
  }

  /* Camera distance: view_z moves by view_z_rate within 0..&1000 and
   * remembers where it stops; with no rate it returns to view_z_rest. */
  r0_view_z = (s32) ldr_ws(view_z);
  r1_rest   = (s32) ldr_ws(view_z_rest);
  r2_rate   = (s32) ldr_ws(view_z_rate);
  if (r2_rate != 0)
  {
    r0_view_z += r2_rate;
    if (r0_view_z > 0x1000)
      r0_view_z -= r2_rate;
    if (r0_view_z < 0)
      r0_view_z -= r2_rate;
    if (r0_view_z > 0)
      r1_rest = r0_view_z;
    str_ws(view_z, (u32) r0_view_z);
    str_ws(view_z_rest, (u32) r1_rest);
  }
  else
  {
    /* Conv: as in the original, a step up that passes view_z_rest is
     * taken back by the second test. */
    if (r0_view_z < r1_rest)
    {
      r0_view_z += 4;
      str_ws(view_z, (u32) r0_view_z);
    }
    if (r0_view_z > r1_rest)
    {
      r0_view_z -= 4;
      str_ws(view_z, (u32) r0_view_z);
    }
  }

  return section_PLAYER_INPUT;
}

/**
 * Add the joystick or key turn rates to the ship's, multiply by
 * inertia/256 and store each if it stays below &600 in size.
 *
 * Conv: the original inlines this after each of the three readers
 * ($9308, $93A0 and $9480).
 *
 * \param[in] state   The game.
 * \param[in] r8_ship The player's ship. (was r8)
 * \param[in] r4      Pitch rate to add. (was r4)
 * \param[in] r5      Yaw rate to add, or roll for ship 1. (was r5)
 */
static void add_turn_rates(magstate_t *state, u32 r8_ship, s32 r4, s32 r5)
{
  u32 r3_rate;    /* offset of the yaw or roll rate (was r3) */
  u32 r6_inertia; /* inertia (was r6) */
  s32 r0_rate;    /* rate (was r0) */
  s32 r1_size;    /* its size (was r1) */

  r3_rate    = ldr_ws(ship) == 0 ? obj_YAW : obj_ROLL;
  r6_inertia = ldr_ws(inertia);
  r0_rate    = (s32) ldr(state, r8_ship + r3_rate) + r5;
  r0_rate    = asr_reg((s32) (r6_inertia * (u32) r0_rate), 8);
  r1_size    = r0_rate < 0 ? -r0_rate : r0_rate;
  if (r1_size < 0x600)
    str(state, r8_ship + r3_rate, (u32) r0_rate);
  r0_rate = (s32) ldr(state, r8_ship + obj_PITCH) + r4;
  r0_rate = asr_reg((s32) (r6_inertia * (u32) r0_rate), 8);
  r1_size = r0_rate < 0 ? -r0_rate : r0_rate;
  if (r1_size < 0x600)
    str(state, r8_ship + obj_PITCH, (u32) r0_rate);
}

/** Is the key with this INKEY number (negated) down? (OS_Byte &81) */
static int inkey(magstate_t *state, u32 r1_key)
{
  u32 r2;

  r2 = 0xFF;
  os_byte(state, 0x81, &r1_key, &r2);
  return r1_key == 0xFF;
}

/**
 * $91C8: Read the controls
 *
 * Only while playing and the ship is active. Counts down the demo's time
 * limit and the fire reload. Reads the controls given by ws.control and
 * adds them to the ship's turn rates: +&80 pitch, +&88 yaw (+&84 roll for
 * ship 1). Ship 1's yaw rate dies away. Then thrust.
 *
 * \return The next section: fire, or move_objects when not playing.
 */
static section_t player_input(magstate_t *state)
{
  u32 r8_ship;     /* the player's ship (was r8) */
  s32 r0_value;    /* demo_time or the reload count (was r0) */
  u32 r0_control;  /* ws.control (was r0) */
  u32 r0_word;     /* first word of the mouse block (was r0) */
  u32 r1_word;     /* second word of the mouse block (was r1) */
  s32 r0_x;        /* mouse x / 4 (was r0) */
  s32 r1_y;        /* mouse y / 4 (was r1) */
  u32 r6_inertia;  /* inertia (was r6) */
  s32 r4_pitch;    /* pitch rate to add (was r4) */
  s32 r5_yaw;      /* yaw or roll rate to add (was r5) */
  s32 r6_speed;    /* turn_speed (was r6) */
  u32 r0_bits;     /* joystick bits (was r0) */
  u32 r7_keys;     /* turn_keys (was r7) */
  s32 r0_rate;     /* ship 1's yaw rate (was r0) */
  u32 r10_thrust;  /* thrust mantissa (was r10) */
  u32 r11_thrust;  /* thrust exponent (was r11) */
  int i;           /* axis */
  s32 m;           /* mantissa of the product */
  s32 e;           /* exponent of the product */
  s32 r6_m;        /* velocity mantissa (was r6, r9 or r11) */
  s32 r7_e;        /* velocity exponent (was r7, r10 or lr) */

  r8_ship = ldr_ws(objects);
  if (ldrb(state, r8_ship + obj_ACTIVE) == 0)
    return section_MOVE_OBJECTS;
  if (ldr_ws(game_state) != 1)
    return section_MOVE_OBJECTS;

  /* The demo's time limit: when demo_time runs out, strength and lives
   * become -1, so the game ends. The full game has no time limit. Count
   * down the fire reload (+&2C). */
  if (!FULL)
  {
    r0_value = (s32) ldr_ws(demo_time) - 1;
    str_ws(demo_time, (u32) r0_value);
    if (r0_value < 0)
    {
      str(state, r8_ship + obj_SHIELD, 0xFFFFFFFFu);
      str_ws(lives, 0xFFFFFFFFu);
    }
  }
  r0_value = (s32) ldr(state, r8_ship + 0x2C);
  if (r0_value > 0)
    str(state, r8_ship + 0x2C, (u32) (r0_value - 1));

  r0_control = ldr_ws(control);
  if (r0_control == 0)
  {
    /* Control 0: the mouse. Read its position (OS_Word &15,4) from the
     * block's bytes 1-2 (x) and 3-4 (y); a quarter of each is the yaw
     * rate (roll for ship 1) and the pitch rate. */
    strb_ws(scratch, 4);
    os_word(state, 0x15, WS + ws_scratch);
    r0_word = ldr_ws(scratch);
    r1_word = ldr_ws(scratch + 4);
    r1_word = (r1_word << 8) + (r0_word >> 24);
    r0_x    = asr_reg((s32) (r0_word << 8), 18);
    r1_y    = asr_reg((s32) (r1_word << 16), 18);
    if (ldr_ws(ship) == 0)
      str(state, r8_ship + obj_YAW, (u32) r0_x);
    else
      str(state, r8_ship + obj_ROLL, (u32) r0_x);
    str(state, r8_ship + obj_PITCH, (u32) r1_y);

    /* Multiply both by inertia/256 and put the mouse at four times the
     * result (OS_Word &15,3), so that the turn dies away when the mouse
     * is still. Each becomes a 16-bit value: the sign is taken off and
     * put back around the shift. */
    r6_inertia = ldr_ws(inertia);
    r0_x       = asr_reg((s32) (r6_inertia * (u32) r0_x), 8);
    r0_word    = r0_x < 0 ? 0u - ((0u - (u32) r0_x) << 18)
                          : (u32) r0_x << 18;
    r0_word  >>= 16;
    r1_y       = asr_reg((s32) (r6_inertia * (u32) r1_y), 8);
    r1_word    = r1_y < 0 ? 0u - ((0u - (u32) r1_y) << 18)
                          : (u32) r1_y << 18;
    r1_word  >>= 16;
    strb_ws(scratch + 3, 3);
    str_ws(scratch + 4, r0_word + (r1_word << 16));
    os_word(state, 0x15, WS + ws_scratch + 3);
  }
  else if (r0_control == 1)
  {
    /* Control 1: Acorn joystick (Joystick_Read). Dead zone +/-&20.
     * Conv: there is no Joystick module, so XJoystick_Read returns an
     * error (V set) and the original goes straight on to $94D4. */
  }
  else if (r0_control == 2)
  {
    /* Control 2: the &33A0000 joystick. Bits: 8 right, 4 left, 1 up,
     * 2 down, &10 fire. */
    r4_pitch = 0;
    r5_yaw   = 0;
    r6_speed = (s32) ldr_ws(turn_speed);
    r0_bits  = joystick_read(state);
    if (r0_bits & 8)
      r4_pitch = r6_speed;
    if (r0_bits & 4)
      r4_pitch = -r6_speed;
    if (r0_bits & 1)
      r5_yaw = r6_speed;
    if (r0_bits & 2)
      r5_yaw = -r6_speed;
    str_ws(joy_fire, r0_bits & 0x10);
    add_turn_rates(state, r8_ship, r4_pitch, r5_yaw);
  }
  else
  {
    /* Controls 3 and 4: four keys from ws.turn_keys, each a negated
     * INKEY number: pitch +, pitch -, yaw +, yaw -. */
    r4_pitch = 0;
    r5_yaw   = 0;
    r6_speed = (s32) ldr_ws(turn_speed);
    r7_keys  = ldr_ws(turn_keys);
    if (inkey(state, 0u - (r7_keys & 0xFF)))
      r4_pitch = r6_speed;
    if (inkey(state, 0u - ((r7_keys >> 8) & 0xFF)))
      r4_pitch = -r6_speed;
    if (inkey(state, 0u - ((r7_keys >> 16) & 0xFF)))
      r5_yaw = r6_speed;
    if (inkey(state, 0u - (r7_keys >> 24)))
      r5_yaw = -r6_speed;
    add_turn_rates(state, r8_ship, r4_pitch, r5_yaw);
  }

  /* Ship 1 has no yaw input: its yaw rate decays by &EB/256 a frame. */
  if (ldr_ws(ship) != 0)
  {
    r0_rate = (s32) ldr(state, r8_ship + obj_YAW);
    if (r0_rate < 0)
      r0_rate = (s32) (0u - (((0u - (u32) r0_rate) * 0xEB) >> 8));
    else
      r0_rate = (s32) (((u32) r0_rate * 0xEB) >> 8);
    str(state, r8_ship + obj_YAW, (u32) r0_rate);
  }

  /* Thrust key: flag +&1B := 1, and velocity (+&50) += thrust (+&48) x
   * the third row of the matrix (+&BC), the direction of travel. */
  strb(state, r8_ship + 0x1B, 0);
  if (!inkey(state, ldr_ws(thrust_key)))
    return section_FIRE;
  strb(state, r8_ship + 0x1B, 1);
  r10_thrust = ldr(state, r8_ship + 0x48);
  r11_thrust = ldr(state, r8_ship + obj_THRUST_E);
  for (i = 0; i < 3; i++)
  {
    m    = (s32) ldr(state, r8_ship + obj_MATRIX + 0x30 + (u32) i * 8);
    e    = (s32) ldr(state, r8_ship + obj_MATRIX + 0x30 + (u32) i * 8 + 4);
    fmulsp(&m, &e, (s32) r10_thrust, (s32) r11_thrust);
    r6_m = (s32) ldr(state, r8_ship + obj_VELOCITY + (u32) i * 8);
    r7_e = (s32) ldr(state, r8_ship + obj_VELOCITY + (u32) i * 8 + 4);
    fadd(&r6_m, &r7_e, m, e);
    str(state, r8_ship + obj_VELOCITY + (u32) i * 8, (u32) r6_m);
    str(state, r8_ship + obj_VELOCITY + (u32) i * 8 + 4, (u32) r7_e);
  }

  return section_FIRE;
}

/**
 * $97C0: Fire
 *
 * Fire key or joystick button. +&2C is the reload count: a shot takes it to
 * -1, a second shot to -2, which reloads it with +&30 (8 for ship 0, 5 for
 * ship 1); ship 1 reloads after each shot. So ship 0 fires pairs.
 * player_input counts the reload down to 0. A shot is a free object of type
 * &3F that starts at the ship's position, orientation and velocity and
 * flies ahead.
 *
 * \return The next section: special_launch.
 */
static section_t fire(magstate_t *state)
{
  u32 r8_ship;   /* the player's ship (was r8) */
  s32 r0_reload; /* reload count (was r0) */
  u32 r1_reload; /* +&30 (was r1) */
  u32 sp_entry;  /* object list entry (was sp) */
  u32 r9_shot;   /* the shot (was r9) */
  int i;         /* loop counter */
  s32 sp_m;      /* gun offset mantissa (was sp) */
  s32 r0_m;      /* mantissa (was r0) */
  s32 r1_e;      /* exponent (was r1) */
  s32 r2_m;      /* mantissa (was r2) */
  s32 r3_e;      /* exponent (was r3) */

  r8_ship = ldr_ws(objects);
  if (!inkey(state, ldr_ws(fire_key)) && ldr_ws(joy_fire) == 0)
    return section_SPECIAL_LAUNCH;
  r0_reload = (s32) ldr(state, r8_ship + 0x2C);
  if (r0_reload > 0)
    return section_SPECIAL_LAUNCH;
  r0_reload--;
  str(state, r8_ship + 0x2C, (u32) r0_reload);
  r1_reload = ldr(state, r8_ship + 0x30);
  if (r0_reload == -2)
    str(state, r8_ship + 0x2C, r1_reload);
  if (ldr_ws(ship) == 1)
    str(state, r8_ship + 0x2C, r1_reload);

  /* A shot is a free object of type &3F. Play the fire sound on voice 1.
   * Conv: r6 (wait) is whatever player_input left in it, such as a float
   * mantissa from the thrust sum, so it is rarely 0. The port passes 1. */
  sp_entry = WS + ws_objects;
  for (;;)
  {
    r9_shot = ldr(state, sp_entry);
    sp_entry += 4;
    if (r9_shot == END_MARKER)
      return section_SPECIAL_LAUNCH;
    if (ldrb(state, r9_shot + obj_ACTIVE) != 0)
      continue;
    if (ldrb(state, r9_shot + obj_TYPE) == 0x3F)
      break;
  }
  dsym_play_instr_packed(state, 1, ldr_ws(sounds), 5, 1);

  /* The shot starts at the ship's position, orientation and velocity,
   * at full strength, and joins the active list. */
  for (i = 0; i < 6; i++)
    str(state,
        r9_shot + obj_POSITION + (u32) i * 4,
        ldr(state, r8_ship + obj_POSITION + (u32) i * 4));
  for (i = 0; i < 18; i++)
    str(state,
        r9_shot + obj_MATRIX + (u32) i * 4,
        ldr(state, r8_ship + obj_MATRIX + (u32) i * 4));
  for (i = 0; i < 6; i++)
    str(state,
        r9_shot + obj_VELOCITY + (u32) i * 4,
        ldr(state, r8_ship + obj_VELOCITY + (u32) i * 4));
  str(state, r9_shot + obj_SHIELD, ldr(state, r9_shot + obj_STRENGTH));
  strb(state, r9_shot + obj_ACTIVE, 1);
  list_append(state, WS + ws_active, r9_shot);

  /* Ship 0 has two guns: move the shot sideways along the first row
   * (+&8C) by &FF00 x 2^-9 (about 127), to the left or right by the
   * display bank, so the guns take turns. */
  if (ldr_ws(ship) != 1)
  {
    sp_m = 0xFF00;
    if (ldr_ws(display_bank) != 0)
      sp_m = -sp_m;
    for (i = 0; i < 3; i++)
    {
      r0_m = (s32) ldr(state, r9_shot + obj_MATRIX + (u32) i * 8);
      r1_e = (s32) ldr(state, r9_shot + obj_MATRIX + (u32) i * 8 + 4);
      r2_m = (s32) ldr(state, r9_shot + obj_POSITION + (u32) i * 8);
      r3_e = (s32) ldr(state, r9_shot + obj_POSITION + (u32) i * 8 + 4);
      fmulsp(&r0_m, &r1_e, sp_m, 9);
      fadd(&r2_m, &r3_e, r0_m, r1_e);
      str(state, r9_shot + obj_POSITION + (u32) i * 8, (u32) r2_m);
      str(state, r9_shot + obj_POSITION + (u32) i * 8 + 4, (u32) r3_e);
    }
  }

  /* Shot velocity += the third row x 512: it flies ahead of the ship. */
  for (i = 0; i < 3; i++)
  {
    r0_m = (s32) ldr(state, r9_shot + obj_MATRIX + 0x30 + (u32) i * 8);
    r1_e = (s32) ldr(state, r9_shot + obj_MATRIX + 0x30 + (u32) i * 8 + 4);
    r2_m = (s32) ldr(state, r9_shot + obj_VELOCITY + (u32) i * 8);
    r3_e = (s32) ldr(state, r9_shot + obj_VELOCITY + (u32) i * 8 + 4);
    fadd(&r2_m, &r3_e, r0_m, r1_e - 9);
    str(state, r9_shot + obj_VELOCITY + (u32) i * 8, (u32) r2_m);
    str(state, r9_shot + obj_VELOCITY + (u32) i * 8 + 4, (u32) r3_e);
  }

  return section_SPECIAL_LAUNCH;
}

/**
 * $BF58: Power-ups run out (full game)
 *
 * rapid_time counts down; when it reaches 0 rapid fire ends: got_rapid
 * := 0, sound +&14 and the reload period (+&30) back to 8 for ship 0 or 5
 * for ship 1. thrust_time counts down likewise; when it reaches 0 the
 * thrust power-up ends: got_thrust := 0, sound +&14 and the thrust
 * exponent (+&4C) back to &C.
 *
 * Conv: the original plays each sound with r6 left over from before; the
 * port waits for the voice's last note (r6 non-zero).
 *
 * \param[in] state   The game.
 * \param[in] r8_ship The ship, objects[0]. (was r8)
 */
static void power_up_timeouts(magstate_t *state, u32 r8_ship)
{
  s32 r0_time; /* time left less 1 (was r0) */

  r0_time = (s32) ldr_ws(rapid_time) - 1;
  if (r0_time >= 0)
    str_ws(rapid_time, (u32) r0_time);
  if (r0_time == 0)
  {
    strb_ws(got_rapid, 0);
    dsym_play_instr_packed(state, 2, ldr_ws(sounds + 0x14), 5, 1);
    str(state, r8_ship + 0x30, ldr_ws(ship) == 0 ? 8 : 5);
  }

  r0_time = (s32) ldr_ws(thrust_time) - 1;
  if (r0_time >= 0)
    str_ws(thrust_time, (u32) r0_time);
  if (r0_time == 0)
  {
    strb_ws(got_thrust, 0);
    dsym_play_instr_packed(state, 2, ldr_ws(sounds + 0x14), 5, 1);
    str(state, r8_ship + 0x4C, 0xC);
  }
}

/**
 * $9D74: Launch a special, move the camera and pause
 *
 * Special key: if any are left, a target is chosen and object 6 is not
 * active, launches object 6 from the ship. Then Cursor Up and Down move the
 * camera and F1 pauses.
 *
 * \return The next section: move_objects.
 */
static section_t special_launch(magstate_t *state)
{
  u32 r8_ship;    /* the player's ship (was r8) */
  u32 r9_special; /* object 6 (was r9) */
  int i;          /* loop counter */
  u32 r9_drone;   /* object 7 (was r9) */
  s32 r3_rate;    /* view_z_rate (was r3) */
  u32 r1;         /* OS_Byte argument */
  u32 r2;         /* OS_Byte argument */

  r8_ship = ldr_ws(objects);
  if (inkey(state, ldr_ws(special_key)) &&
      (s32) ldr_ws(specials) > 0 &&
      ldr_ws(target) != 0)
  {
    r9_special = ldr_ws(objects + 0x18);
    if (ldrb(state, r9_special + obj_ACTIVE) == 0)
    {
      str_ws(specials, ldr_ws(specials) - 1);

      /* The special copies the ship's position, orientation and velocity,
       * takes full strength, timer +&1A := &96 and no turn, and joins the
       * active list. */
      for (i = 0; i < 6; i++)
        str(state,
            r9_special + obj_POSITION + (u32) i * 4,
            ldr(state, r8_ship + obj_POSITION + (u32) i * 4));
      for (i = 0; i < 18; i++)
        str(state,
            r9_special + obj_MATRIX + (u32) i * 4,
            ldr(state, r8_ship + obj_MATRIX + (u32) i * 4));
      for (i = 0; i < 6; i++)
        str(state,
            r9_special + obj_VELOCITY + (u32) i * 4,
            ldr(state, r8_ship + obj_VELOCITY + (u32) i * 4));
      str(state,
          r9_special + obj_SHIELD,
          ldr(state, r9_special + obj_STRENGTH));
      strb(state, r9_special + 0x1A, 0x96);
      str(state, r9_special + obj_PITCH, 0);
      str(state, r9_special + obj_ROLL, 0);
      str(state, r9_special + obj_YAW, 0);
      strb(state, r9_special + obj_ACTIVE, 1);
      list_append(state, WS + ws_active, r9_special);

      /* Play the special's sound on voice 1. r6 is still the last word
       * the matrix copy loaded: the exponent at +&C8. */
      dsym_play_instr_packed(state,
                             1,
                             ldr_ws(sounds + 8),
                             5,
                             ldr(state, r8_ship + 0xC8));
    }
  }

  /* $BE80, full game: an active drone (object 7) takes the ship's position
   * and orientation. */
  r9_drone = ldr_ws(objects + 0x1C);
  if (FULL && ldrb(state, r9_drone + obj_ACTIVE) != 0)
  {
    for (i = 0; i < 6; i++)
      str(state,
          r9_drone + obj_POSITION + (u32) i * 4,
          ldr(state, r8_ship + obj_POSITION + (u32) i * 4));
    for (i = 0; i < 18; i++)
      str(state,
          r9_drone + obj_MATRIX + (u32) i * 4,
          ldr(state, r8_ship + obj_MATRIX + (u32) i * 4));
  }

  /* Cursor Up and Down: add +/-4 to view_z_rate, then damp it by
   * &F0/256. */
  r3_rate = (s32) ldr_ws(view_z_rate);
  if (inkey(state, 0xFFFFFFD6u)) /* INKEY -42: Cursor Down */
    r3_rate += 4;
  if (inkey(state, 0xFFFFFFC6u)) /* INKEY -58: Cursor Up */
    r3_rate -= 4;
  if (r3_rate < 0)
    r3_rate = (s32) (0u - (((0u - (u32) r3_rate) * 0xF0) >> 8));
  else
    r3_rate = (s32) (((u32) r3_rate * 0xF0) >> 8);
  str_ws(view_z_rate, (u32) r3_rate);

  /* F1 pauses the game until Space or Select is pressed.
   * Conv: the original busy-waits on the keys; here each pass waits for a
   * vertical sync, so that the host can see the keys and the window. */
  if (inkey(state, 0xFFFFFF8Eu)) /* INKEY -114: F1 */
    while (!inkey(state, 0xFFFFFF9Du) &&  /* INKEY -99: Space */
           !inkey(state, 0xFFFFFFF6u))    /* INKEY -10: Select (mouse) */
      os_byte(state, 0x13, &r1, &r2);

  if (FULL)
    power_up_timeouts(state, r8_ship);

  return section_MOVE_OBJECTS;
}

/**
 * $9F04: Move the objects
 *
 * Walk the enemies, rocks, debris and active lists in turn (move_list 0-3),
 * one object per pass (move_index). The sections from object_turn to
 * next_object move the object, then come back here.
 *
 * \return The next section: object_turn, or draw_scene after the end of
 * the active list.
 */
static section_t move_objects(magstate_t *state)
{
  u32 r0_index; /* move_index (was r0) */
  u32 lr_list;  /* move_list (was lr) */
  u32 r8_list;  /* the list's address (was r8) */
  u32 r8_obj;   /* the object (was r8) */

  r0_index = ldr_ws(move_index);
  lr_list  = ldr_ws(move_list);
  switch (lr_list)
  {
    case 0:
      r8_list = WS + ws_enemies;
      break;
    case 1:
      r8_list = WS + ws_rocks;
      break;
    case 2:
      r8_list = WS + ws_debris;
      break;
    case 3:
      r8_list = WS + ws_active;
      break;
    default:
      return section_DRAW_SCENE;
  }

  r8_obj = ldr(state, r8_list + r0_index * 4);
  if (r8_obj != END_MARKER)
  {
    state->object = r8_obj;
    return section_OBJECT_TURN;
  }

  /* The active list (move_list 3): after its end the moves are done. */
  if (lr_list == 3)
    return section_DRAW_SCENE;

  /* End of a list: start the next one at index 0. */
  str_ws(move_index, 0);
  str_ws(move_list, ldr_ws(move_list) + 1);
  return section_MOVE_OBJECTS;
}

/** Load a float (m, e): two words at addr. */
static void ldrf(magstate_t *state, u32 addr, s32 *m, s32 *e)
{
  *m = (s32) ldr(state, addr);
  *e = (s32) ldr(state, addr + 4);
}

/** Store a float (m, e): two words at addr. */
static void strf(magstate_t *state, u32 addr, s32 m, s32 e)
{
  str(state, addr, (u32) m);
  str(state, addr + 4, (u32) e);
}

/** Negate a mantissa (RSB rN, rN, #0) without signed overflow. */
static s32 negm(s32 m)
{
  return (s32) (0u - (u32) m);
}

/**
 * Turn one row of the matrix by the rotation vector (r9, A, C) (part of
 * $A230, $AB38 and their copies in roll and yaw).
 *
 * row := row + w x row, where w x row is the cross product with the
 * rotation vector. The x, y and z of the row are taken before any of them
 * changes.
 *
 * \param[in] r8_obj The object. (was r8)
 * \param[in] row    The row's address.
 * \param[in] r6_m   Mantissa of A, cos a x sin t x sin b. (was r6)
 * \param[in] r7_e   Exponent of A. (was r7)
 * \param[in] r9_m   Mantissa of B, sin t x sin a. (was r9)
 * \param[in] r10_e  Exponent of B. (was r10)
 * \param[in] r11_m  Mantissa of C, cos a x sin t x cos b. (was r11)
 * \param[in] r12_e  Exponent of C. (was r12)
 */
static void row_turn(magstate_t *state,
                     u32         r8_obj,
                     u32         row,
                     s32         r6_m,
                     s32         r7_e,
                     s32         r9_m,
                     s32         r10_e,
                     s32         r11_m,
                     s32         r12_e)
{
  s32 r0_m;  /* row x (was r0) */
  s32 r1_e;  /* (was r1) */
  s32 r2_m;  /* row y (was r2) */
  s32 r3_e;  /* (was r3) */
  s32 r4_m;  /* row z (was r4) */
  s32 r5_e;  /* (was r5) */
  s32 sp_m;  /* product (was sp) */
  s32 lr_e;  /* (was lr) */

  ldrf(state, row, &r0_m, &r1_e);
  ldrf(state, row + 8, &r2_m, &r3_e);
  ldrf(state, row + 16, &r4_m, &r5_e);

  /* x := x + A z - C y. C is kept in the object's first two words.
   * Conv: words +0 and +4 of the object are its scratch space. */
  sp_m = r11_m;
  lr_e = r12_e;
  fmulsp(&sp_m, &lr_e, r2_m, r3_e);
  sp_m = negm(sp_m);
  strf(state, r8_obj, r11_m, r12_e);
  r11_m = r6_m;
  r12_e = r7_e;
  fmulsp(&r11_m, &r12_e, r4_m, r5_e);
  fadd(&r11_m, &r12_e, sp_m, lr_e);
  fadd(&r11_m, &r12_e, r0_m, r1_e);
  strf(state, row, r11_m, r12_e);

  /* y := C x + y - B z. */
  ldrf(state, r8_obj, &r11_m, &r12_e);
  fmulsp(&r11_m, &r12_e, r0_m, r1_e);
  fadd(&r11_m, &r12_e, r2_m, r3_e);
  sp_m = r9_m;
  lr_e = r10_e;
  fmulsp(&sp_m, &lr_e, r4_m, r5_e);
  sp_m = negm(sp_m);
  fadd(&r11_m, &r12_e, sp_m, lr_e);
  strf(state, row + 8, r11_m, r12_e);

  /* z := -A x + B y + z. */
  r11_m = r6_m;
  r12_e = r7_e;
  fmulsp(&r11_m, &r12_e, r0_m, r1_e);
  r11_m = negm(r11_m);
  sp_m  = r9_m;
  lr_e  = r10_e;
  fmulsp(&sp_m, &lr_e, r2_m, r3_e);
  fadd(&r11_m, &r12_e, sp_m, lr_e);
  fadd(&r11_m, &r12_e, r4_m, r5_e);
  strf(state, row + 16, r11_m, r12_e);
}

/**
 * Rebuild a row of the matrix as the cross product of two others (part of
 * $A770, $B078 and their copies in roll and yaw).
 *
 * For each component i, with j and k the next two in turn:
 * dst_i = src_j axis_k - axis_j src_k, or with second set,
 * dst_i = axis_j src_k - src_j axis_k. The products are taken in the same
 * order either way; only the negated one differs.
 *
 * \param[in] dst    The row to write.
 * \param[in] src    The row just turned.
 * \param[in] axis   The axis row.
 * \param[in] second Zero for the first order, non-zero for the second.
 */
static void row_cross(magstate_t *state,
                      u32         dst,
                      u32         src,
                      u32         axis,
                      int         second)
{
  int i;    /* component */
  u32 j;    /* next component's offset */
  u32 k;    /* the one after */
  s32 r0_m; /* src_j, then the result (was r0) */
  s32 r1_e; /* (was r1) */
  s32 r2_m; /* src_k (was r2) */
  s32 r3_e; /* (was r3) */
  s32 r4_m; /* axis_j (was r4) */
  s32 r5_e; /* (was r5) */
  s32 r6_m; /* axis_k (was r6) */
  s32 r7_e; /* (was r7) */

  for (i = 0; i < 3; i++)
  {
    j = (u32) ((i + 1) % 3) * 8;
    k = (u32) ((i + 2) % 3) * 8;
    ldrf(state, src + j, &r0_m, &r1_e);
    ldrf(state, src + k, &r2_m, &r3_e);
    ldrf(state, axis + j, &r4_m, &r5_e);
    ldrf(state, axis + k, &r6_m, &r7_e);
    fmulsp(&r4_m, &r5_e, r2_m, r3_e);
    if (!second)
      r4_m = negm(r4_m);
    fmulsp(&r0_m, &r1_e, r6_m, r7_e);
    if (second)
      r0_m = negm(r0_m);
    fadd(&r0_m, &r1_e, r4_m, r5_e);
    strf(state, dst + (u32) i * 8, r0_m, r1_e);
  }
}

/**
 * Turn the matrix about one of its rows (pitch $9FAC, roll $B43C or yaw
 * $C8CC; the three are the same code with other offsets).
 *
 * The angles come from the tables: a = asin of the axis row's x, b = asin
 * of y / cos a, with cos b taking the sign of z; t, the turn this frame,
 * indexes sin_table directly with the rate, so the rotation is rate x
 * pi/8192 a frame. Those make the rotation vector, and the turned row and
 * then the cross product rebuild the other two rows. A byte flips each
 * frame to swap which of the two rows is turned, so that rounding errors do
 * not build up on one side.
 *
 * \param[in] r8_obj   The object. (was r8)
 * \param[in] rate_off Offset of the turn rate: +&80, +&84 or +&88.
 * \param[in] flip_off Offset of the flip byte: +&1C, +&1D or +&1E.
 * \param[in] axis     The axis row's offset.
 * \param[in] row_p    The row turned when the flip byte becomes 0.
 * \param[in] row_q    The row turned when the flip byte becomes 1.
 */
static void object_turn_axis(magstate_t *state,
                             u32         r8_obj,
                             u32         rate_off,
                             u32         flip_off,
                             u32         axis,
                             u32         row_p,
                             u32         row_q)
{
  u32 r9_asin;   /* asin_table (was r9) */
  u32 r10_sin;   /* sin_table (was r10) */
  u32 r11_recip; /* recip_table (was r11) */
  s32 r0_m;      /* axis x, sin a (was r0) */
  s32 r1_e;      /* (was r1) */
  s32 r2_m;      /* a, then sin b (was r2) */
  s32 r4_m;      /* cos a (was r4) */
  s32 r5_e;      /* (was r5) */
  s32 r3_e;      /* (was r3) */
  s32 r6_m;      /* 1 / cos a, then cos b, then A (was r6) */
  s32 r7_e;      /* (was r7) */
  int neg;       /* the N flag */
  s32 sp_rate;   /* the turn rate (was sp) */
  s32 r9_m;      /* sin t, then B (was r9) */
  s32 r10_e;     /* (was r10) */
  s32 sp_m;      /* cos a x sin t (was sp) */
  s32 lr_e;      /* (was lr) */
  s32 r11_m;     /* C (was r11) */
  s32 r12_e;     /* (was r12) */
  u32 r0_flip;   /* the flip byte (was r0) */

  r9_asin   = WS + ws_asin_table;
  r10_sin   = WS + ws_sin_table;
  r11_recip = WS + ws_recip_table;

  /* a = asin(x of the axis row) from asin_table, a word per 2^-12, here
   * indexed in bytes; cos(a) = sin(a + pi/2) from sin_table (r4, r5). */
  ldrf(state, r8_obj + axis, &r0_m, &r1_e);
  r2_m = (s32) ((u32) asr_reg(r0_m, (u32) (r1_e - 0xE)) & ~3u);
  if (r2_m < 0)
    r2_m = negm((s32) ldr(state, r9_asin - (u32) r2_m));
  else
    r2_m = (s32) ldr(state, r9_asin + (u32) r2_m);
  r4_m = r2_m + 0x1000;
  if (r4_m > 0x1000)
    r4_m = 0x2000 - r4_m;
  if (r4_m < 0)
    r4_m = 0;
  funpack(ldr(state, r10_sin + (u32) r4_m * 4), &r4_m, &r5_e);
  if (r4_m == 0)
  {
    /* cos(a) = 0: the axis row lies along x; use sin b as zero and cos b
     * as 1.0. */
    r2_m = 0;
    r3_e = 0xFF;
    r6_m = 0x8000;
    r7_e = 0xF;
  }
  else
  {
    /* 1/cos(a) from recip_table, so sin(b) = y / cos(a).
     * Conv: the original tests only the sign of y, not of y ^ 1/cos(a),
     * before it multiplies; 1/cos(a) is never negative here, so this is
     * FMULSP. */
    funpack(ldr(state,
                r11_recip + (u32) asr_reg(r4_m, (u32) (r5_e - 0xE)) * 4),
            &r6_m,
            &r7_e);
    r7_e -= 0xE;
    ldrf(state, r8_obj + axis + 8, &r2_m, &r3_e);
    fmulsp(&r2_m, &r3_e, r6_m, r7_e);

    /* b = asin(sin b); cos(b) = sin(b + pi/2), negated when z <= 0. */
    r6_m = asr_reg(r2_m, (u32) (r3_e - 0xC));
    neg  = r6_m < 0;
    if (neg)
      r6_m = negm(r6_m);
    r6_m = (s32) ldr(state, r9_asin + (u32) r6_m * 4);
    if (neg)
      r6_m = negm(r6_m);
    r6_m += 0x1000;
    if (r6_m > 0x1000)
      r6_m = 0x2000 - r6_m;
    if (r6_m >= 0)
    {
      funpack(ldr(state, r10_sin + (u32) r6_m * 4), &r6_m, &r7_e);
    }
    else
    {
      r6_m = 0;
      r7_e = 0xFF;
    }
    /* Conv: quirk preserved: z = 0 also negates (RSBMI, then RSBEQ). */
    if ((s32) ldr(state, r8_obj + axis + 16) <= 0)
      r6_m = negm(r6_m);
  }

  /* sin of the turn from sin_table, with the rate's sign. Then the
   * rotation vector: A = cos a sin t sin b, B = sin t sin a and
   * C = cos a sin t cos b. */
  sp_rate = (s32) ldr(state, r8_obj + rate_off);
  neg     = sp_rate < 0;
  if (neg)
    sp_rate = negm(sp_rate);
  funpack(ldr(state, r10_sin + (u32) sp_rate * 4), &r9_m, &r10_e);
  if (neg)
    r9_m = negm(r9_m);
  sp_m = r4_m;
  lr_e = r5_e;
  fmulsp(&sp_m, &lr_e, r9_m, r10_e);
  r11_m = sp_m;
  r12_e = lr_e;
  fmulsp(&r11_m, &r12_e, r6_m, r7_e);
  r6_m = sp_m;
  r7_e = lr_e;
  fmulsp(&r6_m, &r7_e, r2_m, r3_e);
  fmulsp(&r9_m, &r10_e, r0_m, r1_e);

  /* The flip byte chooses the row to turn; the cross product with the
   * axis rebuilds the other. */
  r0_flip = ldrb(state, r8_obj + flip_off) ^ 1u;
  strb(state, r8_obj + flip_off, (u8) r0_flip);
  if (r0_flip == 0)
  {
    row_turn(state, r8_obj, r8_obj + row_p,
             r6_m, r7_e, r9_m, r10_e, r11_m, r12_e);
    row_cross(state, r8_obj + row_q, r8_obj + row_p, r8_obj + axis, 0);
  }
  else
  {
    row_turn(state, r8_obj, r8_obj + row_q,
             r6_m, r7_e, r9_m, r10_e, r11_m, r12_e);
    row_cross(state, r8_obj + row_p, r8_obj + row_q, r8_obj + axis, 1);
  }
}

/**
 * $9FAC: Turn the object
 *
 * Pitch turns the second and third rows about the first, roll the third
 * and first about the second, yaw the first and second about the third,
 * each only if its rate is not zero.
 *
 * \return The next section: object_normalise.
 */
static section_t object_turn(magstate_t *state)
{
  u32 r8_obj; /* the object (was r8) */

  r8_obj = state->object;
  if (ldr(state, r8_obj + obj_PITCH) != 0)
    object_turn_axis(state, r8_obj, obj_PITCH, 0x1C,
                     obj_MATRIX, obj_MATRIX + 0x18, obj_MATRIX + 0x30);
  /* $B43C: Roll. */
  if (ldr(state, r8_obj + obj_ROLL) != 0)
    object_turn_axis(state, r8_obj, obj_ROLL, 0x1D,
                     obj_MATRIX + 0x18, obj_MATRIX + 0x30, obj_MATRIX);
  /* $C8CC: Yaw. */
  if (ldr(state, r8_obj + obj_YAW) != 0)
    object_turn_axis(state, r8_obj, obj_YAW, 0x1E,
                     obj_MATRIX + 0x30, obj_MATRIX, obj_MATRIX + 0x18);

  return section_OBJECT_NORMALISE;
}

/**
 * Square a float, inline in the original at each use in $DD5C.
 *
 * As FMULSP, but the like-sign path only, since a square has like signs.
 *
 * \param[in]  m  The mantissa.
 * \param[in]  e  The exponent.
 * \param[out] pm The square's mantissa.
 * \param[out] pe The square's exponent.
 *
 * \return Zero if the bottom 32 bits of m x m, shifted right 15, are zero
 * (the original's BEQ, which skips the row).
 */
static int fsquare(s32 m, s32 e, s32 *pm, s32 *pe)
{
  u32 r6; /* the square (was r6) */
  s32 r7; /* its exponent (was r7) */

  r7 = e + e - 0xF;
  r6 = ((u32) m * (u32) m) >> 15;
  if (r6 & 0x10000)
  {
    r6 >>= 1;
    r7--;
  }
  *pm = (s32) r6;
  *pe = r7;
  return r6 != 0;
}

/**
 * $DD5C: Normalise the object's matrix
 *
 * Each row: length = sqrt(x^2 + y^2 + z^2) from sqrt_table, then
 * 1 / length from recip_table, then x, y and z times that.
 *
 * Conv: quirk preserved: a row is left alone when any of its squares comes
 * to zero in the bottom 32 bits: a mantissa below &B6 in size, or a
 * multiple of &10000, such as -1.0 as (-&10000, 16).
 *
 * \return The next section: object_dead_check.
 */
static section_t object_normalise(magstate_t *state)
{
  u32 r8_obj;  /* the object (was r8) */
  u32 r9_row;  /* the row (was r9) */
  s32 r0_m;    /* x (was r0) */
  s32 r1_e;    /* (was r1) */
  s32 r2_m;    /* y (was r2) */
  s32 r3_e;    /* (was r3) */
  s32 r4_m;    /* z (was r4) */
  s32 r5_e;    /* (was r5) */
  s32 r6_m;    /* sum of squares, then 1 / length (was r6) */
  s32 r7_e;    /* (was r7) */
  s32 r10_m;   /* a square (was r10) */
  s32 r11_e;   /* (was r11) */

  r8_obj = state->object;
  for (r9_row = r8_obj + obj_MATRIX;
       r9_row < r8_obj + obj_MATRIX + 0x48;
       r9_row += 0x18)
  {
    ldrf(state, r9_row, &r0_m, &r1_e);
    ldrf(state, r9_row + 8, &r2_m, &r3_e);
    ldrf(state, r9_row + 16, &r4_m, &r5_e);
    if (!fsquare(r0_m, r1_e, &r6_m, &r7_e))
      continue;
    if (!fsquare(r2_m, r3_e, &r10_m, &r11_e))
      continue;
    fadd(&r6_m, &r7_e, r10_m, r11_e);
    if (!fsquare(r4_m, r5_e, &r10_m, &r11_e))
      continue;
    fadd(&r6_m, &r7_e, r10_m, r11_e);

    /* sqrt_table takes the sum in 2^-11 steps; recip_table the root in
     * 2^-12 steps. */
    r7_e -= 0xB;
    r6_m  = asr_reg(r6_m, (u32) r7_e);
    funpack(ldr(state, WS + ws_sqrt_table + (u32) r6_m * 4), &r6_m, &r7_e);
    r7_e += 6;
    r7_e -= 0xC;
    r6_m  = asr_reg(r6_m, (u32) r7_e);
    funpack(ldr(state, WS + ws_recip_table + (u32) r6_m * 4), &r6_m, &r7_e);
    r7_e -= 0xC;

    fmulsp(&r0_m, &r1_e, r6_m, r7_e);
    strf(state, r9_row, r0_m, r1_e);
    fmulsp(&r2_m, &r3_e, r6_m, r7_e);
    strf(state, r9_row + 8, r2_m, r3_e);
    fmulsp(&r4_m, &r5_e, r6_m, r7_e);
    strf(state, r9_row + 16, r4_m, r5_e);
  }

  return section_OBJECT_DEAD_CHECK;
}

/**
 * Find a free object of a type: one that is not active.
 *
 * Conv: the original inlines this at each place.
 *
 * \param[in] state The game.
 * \param[in] type  The object type.
 *
 * \return The object (was r9), or END_MARKER if there is none.
 */
static u32 find_free(magstate_t *state, u32 type)
{
  u32 sp_entry; /* object list entry (was sp) */
  u32 r9_obj;   /* the object (was r9) */

  for (sp_entry = WS + ws_objects; ; sp_entry += 4)
  {
    r9_obj = ldr(state, sp_entry);
    if (r9_obj == END_MARKER)
      return END_MARKER;
    if (ldrb(state, r9_obj + obj_ACTIVE) == 0 &&
        ldrb(state, r9_obj + obj_TYPE) == type)
      return r9_obj;
  }
}

/**
 * Copy an object's position, matrix and velocity to another.
 *
 * Conv: the original inlines this with LDMIA and STMIA at each place.
 *
 * \param[in] state The game.
 * \param[in] dst   The object to copy to. (was r9)
 * \param[in] src   The object to copy from. (was r8)
 */
static void object_copy(magstate_t *state, u32 dst, u32 src)
{
  int i; /* loop counter */

  for (i = 0; i < 6; i++)
    str(state,
        dst + obj_POSITION + (u32) i * 4,
        ldr(state, src + obj_POSITION + (u32) i * 4));
  for (i = 0; i < 18; i++)
    str(state,
        dst + obj_MATRIX + (u32) i * 4,
        ldr(state, src + obj_MATRIX + (u32) i * 4));
  for (i = 0; i < 6; i++)
    str(state,
        dst + obj_VELOCITY + (u32) i * 4,
        ldr(state, src + obj_VELOCITY + (u32) i * 4));
}

/**
 * Add a matrix row times a constant to a vector of the object:
 * dst := dst + row x (m, e).
 *
 * \param[in] state The game.
 * \param[in] obj   The object. (was r9)
 * \param[in] row   Offset of the row. (r10 was obj + row)
 * \param[in] dst   Offset of the vector. (r11 was obj + dst)
 * \param[in] m     Mantissa of the constant. (was sp)
 * \param[in] e     Exponent of the constant. (was lr)
 */
static void push_along(magstate_t *state,
                       u32         obj,
                       u32         row,
                       u32         dst,
                       s32         m,
                       s32         e)
{
  int i;    /* loop counter */
  s32 r0_m; /* row mantissa (was r0) */
  s32 r1_e; /* (was r1) */
  s32 r2_m; /* vector mantissa (was r2) */
  s32 r3_e; /* (was r3) */

  for (i = 0; i < 3; i++)
  {
    ldrf(state, obj + row + (u32) i * 8, &r0_m, &r1_e);
    ldrf(state, obj + dst + (u32) i * 8, &r2_m, &r3_e);
    fmulsp(&r0_m, &r1_e, m, e);
    fadd(&r2_m, &r3_e, r0_m, r1_e);
    strf(state, obj + dst + (u32) i * 8, r2_m, r3_e);
  }
}

/**
 * $E56C: Is the object dead?
 *
 * A shield of 0 or below kills the object. Debris goes (debris_gone) and a
 * shot (type x&F) just leaves its list. In a game any other object adds its
 * points (+&3C) to the score. What follows depends on the type. Most
 * objects then break into debris (make_debris).
 *
 * Conv: the sounds here pass r6 as the wait flag. r6 is what the
 * normalisation left, almost never 0, so the port passes 1.
 *
 * \return The next section.
 */
static section_t object_dead_check(magstate_t *state)
{
  u32 r8_obj;    /* the object (was r8) */
  u32 r0_type;   /* its type (was r0) */
  u32 r1_class;  /* the type's top nibble (was r1) */
  u32 sp_entry;  /* object list entry (was sp) */
  u32 r9_other;  /* another object (was r9) */
  int i;         /* loop counter */
  s32 r0_m;      /* escort position mantissa (was r0) */
  s32 r1_e;      /* (was r1) */
  s32 r4_m;      /* type 4 position mantissa (was r4) */
  s32 r5_e;      /* (was r5) */
  u32 r0_shield; /* type 4 shield (was r0) */

  r8_obj = state->object;
  if ((s32) ldr(state, r8_obj + obj_SHIELD) > 0)
    return section_OBJECT_ALIVE;
  r0_type  = ldrb(state, r8_obj + obj_TYPE);
  r1_class = r0_type >> 4;
  if (r1_class == 2)
    return section_DEBRIS_GONE;
  if ((r0_type & 0xF) == 0xF)
    return section_OBJECT_REMOVE;
  if (ldr_ws(game_state) == 1)
    str_ws(score, ldr_ws(score) + ldr(state, r8_obj + 0x3C));

  if (r1_class == 3)
  {
    /* Ships. The special (&31) gone: no target. The drone (&32) gone:
     * got_drone := 0. Play sounds+&20 on voices 1 and 3. */
    if (r0_type == 0x31)
      str_ws(target, 0);
    if (r0_type == 0x32)
      strb_ws(got_drone, 0);
    dsym_play_instr_packed(state, 1, ldr_ws(sounds + 0x20), 5, 1);
    dsym_play_instr_packed(state, 3, ldr_ws(sounds + 0x20), 5, 1);

    /* The player's ship (&30) gone: flash, destroy the drone (object 7,
     * shield -2) and stop: velocity := (&8000, &80), nearly 0. */
    if (ldrb(state, r8_obj + obj_TYPE) == 0x30)
    {
      str_ws(flash, 0xB);
      r9_other = ldr_ws(objects + 0x1C);
      str(state, r9_other + obj_SHIELD, (u32) -2);
      for (i = 0; i < 3; i++)
        strf(state, r8_obj + obj_VELOCITY + (u32) i * 8, 0x8000, 0x80);
    }
    return section_MAKE_DEBRIS;
  }

  if (r1_class != 0)
  {
    /* Rocks &10, &11/&12 and &17/&18 break up. Any other type plays
     * sounds+&30 on voice 0. */
    if (r0_type == 0x10)
      return section_ROCK_SPLIT;
    if (r0_type == 0x11 || r0_type == 0x12)
      return section_ROCK_SPLIT_SMALL;
    if (r0_type == 0x17 || r0_type == 0x18)
      return section_ROCK_SPLIT_FOUR;
    dsym_play_instr_packed(state, 0, ldr_ws(sounds + 0x30), 5, 1);
    return section_MAKE_DEBRIS;
  }

  if (r0_type >= 0xA)
  {
    /* Type &0A-&0E, in a game: stop the tune and play the death sample
     * on voices 2 and 3. A shield of exactly -&FA leaves no debris. */
    if (ldr_ws(game_state) != 1)
      return section_MAKE_DEBRIS;
    dsym_call(state, DSym_TuneControl, 0, 0, 0);
    if (ldr(state, r8_obj + obj_SHIELD) == (u32) -0xFA)
      return section_OBJECT_REMOVE;
    dsym_play_instr_packed(state, 2, ldr_ws(sounds + 0x24), 5, 1);
    dsym_play_instr_packed(state, 3, ldr_ws(sounds + 0x24), 5, 1);
    return section_MAKE_DEBRIS;
  }

  if (r0_type == 4)
  {
    /* Type 4 gone: its escorts (type 5) go too (shield -1). Each escort's
     * position becomes its offset from the type 4.
     * Conv: quirk preserved: r0 is left as the last object's type, or the
     * last z mantissa, and the type 5 test below uses it. */
    for (sp_entry = WS + ws_objects; ; sp_entry += 4)
    {
      r9_other = ldr(state, sp_entry);
      if (r9_other == END_MARKER)
        break;
      r0_type = ldrb(state, r9_other + obj_TYPE);
      if (r0_type != 5)
        continue;
      str(state, r9_other + obj_SHIELD, 0xFFFFFFFFu);
      for (i = 0; i < 3; i++)
      {
        ldrf(state, r9_other + obj_POSITION + (u32) i * 8, &r0_m, &r1_e);
        ldrf(state, r8_obj + obj_POSITION + (u32) i * 8, &r4_m, &r5_e);
        fadd(&r0_m, &r1_e, negm(r4_m), r5_e);
        strf(state, r9_other + obj_POSITION + (u32) i * 8, r0_m, r1_e);
      }
      r0_type = (u32) r0_m;
    }
  }

  if (r0_type == 5)
  {
    /* Type 5 gone: the first type 4, active or not, loses &4000 shield.
     * When that is used up its shield becomes &F in a game, or stays
     * negative in the attract mode. */
    for (sp_entry = WS + ws_objects; ; sp_entry += 4)
    {
      r9_other = ldr(state, sp_entry);
      if (r9_other == END_MARKER)
        break;
      if (ldrb(state, r9_other + obj_TYPE) != 4)
        continue;
      r0_shield = ldr(state, r9_other + obj_SHIELD) - 0x4000;
      if ((s32) r0_shield < 0 && ldr_ws(game_state) == 1)
        r0_shield = 0xF;
      str(state, r9_other + obj_SHIELD, r0_shield);
      break;
    }
  }

  /* In a game play sounds+&20 on voice 2. */
  if (ldr_ws(game_state) == 1)
    dsym_play_instr_packed(state, 2, ldr_ws(sounds + 0x20), 5, 1);
  return section_MAKE_DEBRIS;
}

/**
 * $E998: Debris gone
 *
 * Takes the piece out of the debris list and the object table. Each object
 * after it in the table moves down one place, so its index (+&20) drops
 * by 1.
 *
 * Conv: like the original, the searches do not stop at the end marker.
 *
 * \return The next section: move_objects, at the same index.
 */
static section_t debris_gone(magstate_t *state)
{
  u32 r8_obj;   /* the piece (was r8) */
  u32 sp_entry; /* list entry (was sp) */
  u32 r0_next;  /* the next entry (was r0) */

  r8_obj = state->object;

  sp_entry = WS + ws_debris;
  while (ldr(state, sp_entry) != r8_obj)
    sp_entry += 4;
  do
  {
    r0_next = ldr(state, sp_entry + 4);
    str(state, sp_entry, r0_next);
    sp_entry += 4;
  }
  while (r0_next != END_MARKER);

  sp_entry = WS + ws_objects;
  while (ldr(state, sp_entry) != r8_obj)
    sp_entry += 4;
  do
  {
    r0_next = ldr(state, sp_entry + 4);
    if (r0_next != END_MARKER)
      str(state, r0_next + 0x20, ldr(state, r0_next + 0x20) - 1);
    str(state, sp_entry, r0_next);
    sp_entry += 4;
  }
  while (r0_next != END_MARKER);

  strb(state, r8_obj + obj_ACTIVE, 0);

  /* An ARM2 makes half as many pieces, each counted as 2. */
  str_ws(debris_count, ldr_ws(debris_count) - (ldr_ws(is_arm3) ? 1 : 2));

  return section_MOVE_OBJECTS;
}

/**
 * Make one piece of a broken rock.
 *
 * The piece is a free object of the type. It copies the rock's position,
 * matrix and velocity, takes random pitch and yaw rates from rng (which is
 * not advanced) and full shield. Its position and velocity move along one
 * of its rows. It joins the rocks list.
 *
 * Conv: the original inlines this four times. With no free object it writes
 * through the end marker; the port makes no piece.
 *
 * \param[in] state  The game.
 * \param[in] r8_obj The rock. (was r8)
 * \param[in] type   The piece's type.
 * \param[in] ror1   The first rotate of rng: 3 or 4.
 * \param[in] asr    The rates' shift: 25 or 23.
 * \param[in] row    Offset of the row to move along.
 * \param[in] pos_m  Position step mantissa. (was sp)
 * \param[in] vel_m  Velocity step mantissa. (was sp)
 * \param[in] vel_e  Velocity step exponent. (was lr)
 */
static void rock_piece(magstate_t *state,
                       u32         r8_obj,
                       u32         type,
                       int         ror1,
                       u32         asr,
                       u32         row,
                       s32         pos_m,
                       s32         vel_m,
                       s32         vel_e)
{
  u32 r9_piece; /* the piece (was r9) */
  u32 r0_rng;   /* rng, rotated (was r0) */

  r9_piece = find_free(state, type);
  if (r9_piece == END_MARKER)
    return;
  object_copy(state, r9_piece, r8_obj);
  r0_rng = ror(ldr_ws(rng), ror1);
  str(state, r9_piece + obj_PITCH, (u32) asr_reg((s32) r0_rng, asr));
  r0_rng = ror(r0_rng, 3);
  str(state, r9_piece + obj_YAW, (u32) asr_reg((s32) r0_rng, asr));
  str(state, r9_piece + obj_SHIELD, ldr(state, r9_piece + obj_STRENGTH));
  push_along(state, r9_piece, row, obj_POSITION, pos_m, 9);
  push_along(state, r9_piece, row, obj_VELOCITY, vel_m, vel_e);
  strb(state, r9_piece + obj_ACTIVE, 1);
  list_append(state, WS + ws_rocks, r9_piece);
}

/**
 * $EA14: Rock &10 breaks into an &11 and an &12
 *
 * Plays sounds+&28 on voice 0 and flashes. The pieces part along the
 * second row: (&F000, 9) of position and (&FF00, &A) of velocity each way.
 *
 * \return The next section: make_debris.
 */
static section_t rock_split(magstate_t *state)
{
  u32 r8_obj; /* the rock (was r8) */

  r8_obj = state->object;
  dsym_play_instr_packed(state, 0, ldr_ws(sounds + 0x28), 5, 1);
  str_ws(flash, (u32) -6);
  rock_piece(state, r8_obj, 0x11, 3, 25, obj_MATRIX + 0x18,
             -0xF000, -0xFF00, 0xA);
  rock_piece(state, r8_obj, 0x12, 4, 25, obj_MATRIX + 0x18,
             0xF000, 0xFF00, 0xA);
  return section_MAKE_DEBRIS;
}

/**
 * $F65C: Rock &11 breaks into &13 and &15, rock &12 into &14 and &16
 *
 * Plays sounds+&2C on voice 0 and flashes. The pieces spin faster and part
 * along the third row: (&F000, 9) of position and (&FF00, 9) of velocity
 * each way.
 *
 * Conv: the original compares r0 with &10 after it sets the flash; nothing
 * uses the result.
 *
 * \return The next section: make_debris.
 */
static section_t rock_split_small(magstate_t *state)
{
  u32 r8_obj;  /* the rock (was r8) */
  u32 r0_type; /* its type (was r0) */

  r8_obj = state->object;
  dsym_play_instr_packed(state, 0, ldr_ws(sounds + 0x2C), 5, 1);
  str_ws(flash, (u32) -5);
  r0_type = ldrb(state, r8_obj + obj_TYPE);
  rock_piece(state, r8_obj, r0_type == 0x11 ? 0x13 : 0x14, 3, 23,
             obj_MATRIX + 0x30, -0xF000, -0xFF00, 9);
  r0_type = ldrb(state, r8_obj + obj_TYPE);
  rock_piece(state, r8_obj, r0_type == 0x11 ? 0x15 : 0x16, 4, 23,
             obj_MATRIX + 0x30, 0xF000, 0xFF00, 9);
  return section_MAKE_DEBRIS;
}

/**
 * $10318: Rocks &17 and &18 break into four
 *
 * Plays sounds+&20 on voices 1 and 3. Each piece is a free object of the
 * type at byte +&48 of the rock. Each takes the rock's rows in a different
 * order and sign (lr = 4 to 1), so the four fly off in four directions:
 * odd pieces swap the first and third rows; pieces 3, 2 and 1 negate the
 * third row, both, or the first. Velocity += the third row x (&FF00, 9).
 * The pieces do not turn and join the enemies list.
 *
 * Conv: with no free object the original writes through the end marker;
 * the port makes no piece.
 *
 * \return The next section: make_debris.
 */
static section_t rock_split_four(magstate_t *state)
{
  u32 r8_obj;   /* the rock (was r8) */
  u32 lr_piece; /* pieces to make (was lr) */
  u32 r9_piece; /* the piece (was r9) */
  int i;        /* loop counter */
  u32 r6_from;  /* the rock's row for the piece's third row (was r6) */
  u32 r10_from; /* the rock's row for the piece's first row (was r10) */
  s32 r0_m;     /* velocity mantissa (was r0) */
  s32 r1_e;     /* (was r1) */
  s32 r2_m;     /* row mantissa (was r2) */
  s32 r3_e;     /* (was r3) */

  r8_obj = state->object;
  dsym_play_instr_packed(state, 1, ldr_ws(sounds + 0x20), 5, 1);
  dsym_play_instr_packed(state, 3, ldr_ws(sounds + 0x20), 5, 1);

  for (lr_piece = 4; lr_piece != 0; lr_piece--)
  {
    r9_piece = find_free(state, ldrb(state, r8_obj + 0x48));
    if (r9_piece == END_MARKER)
      continue;

    for (i = 0; i < 6; i++)
    {
      str(state,
          r9_piece + obj_POSITION + (u32) i * 4,
          ldr(state, r8_obj + obj_POSITION + (u32) i * 4));
      str(state,
          r9_piece + obj_MATRIX + 0x18 + (u32) i * 4,
          ldr(state, r8_obj + obj_MATRIX + 0x18 + (u32) i * 4));
    }
    r10_from = (lr_piece & 1) ? obj_MATRIX + 0x30 : obj_MATRIX;
    r6_from  = (lr_piece & 1) ? obj_MATRIX : obj_MATRIX + 0x30;
    for (i = 0; i < 6; i++)
    {
      str(state,
          r9_piece + obj_MATRIX + (u32) i * 4,
          ldr(state, r8_obj + r10_from + (u32) i * 4));
      str(state,
          r9_piece + obj_MATRIX + 0x30 + (u32) i * 4,
          ldr(state, r8_obj + r6_from + (u32) i * 4));
    }
    for (i = 0; i < 3; i++)
    {
      if (lr_piece == 3 || lr_piece == 2)
        str(state,
            r9_piece + obj_MATRIX + 0x30 + (u32) i * 8,
            0u - ldr(state, r9_piece + obj_MATRIX + 0x30 + (u32) i * 8));
      if (lr_piece == 2 || lr_piece == 1)
        str(state,
            r9_piece + obj_MATRIX + (u32) i * 8,
            0u - ldr(state, r9_piece + obj_MATRIX + (u32) i * 8));
    }

    for (i = 0; i < 6; i++)
      str(state,
          r9_piece + obj_VELOCITY + (u32) i * 4,
          ldr(state, r8_obj + obj_VELOCITY + (u32) i * 4));
    for (i = 0; i < 3; i++)
    {
      ldrf(state, r9_piece + obj_VELOCITY + (u32) i * 8, &r0_m, &r1_e);
      ldrf(state, r9_piece + obj_MATRIX + 0x30 + (u32) i * 8, &r2_m, &r3_e);
      fmuls(&r2_m, &r3_e, 0xFF00, 9);
      fadd(&r0_m, &r1_e, r2_m, r3_e);
      strf(state, r9_piece + obj_VELOCITY + (u32) i * 8, r0_m, r1_e);
    }

    str(state, r9_piece + obj_SHIELD, ldr(state, r9_piece + obj_STRENGTH));
    str(state, r9_piece + obj_PITCH, 0);
    str(state, r9_piece + obj_YAW, 0);
    strb(state, r9_piece + obj_ACTIVE, 1);
    list_append(state, WS + ws_enemies, r9_piece);
  }

  return section_MAKE_DEBRIS;
}

/**
 * $10700: Break the dead object into debris
 *
 * Each face of the object (from the list at +&14; on an ARM2 every other
 * face) becomes a piece: a free record from debris_pool, up to &46 pieces
 * in all. The piece is the face alone, at the object's position, turned as
 * the object was. It flies off from the centre of the face, by the vertex
 * array at +8, and lives for 20 to 51 frames.
 *
 * Conv: like the original, the search of debris_pool has no bound;
 * debris_count keeps it in range.
 *
 * \return The next section: make_drop.
 */
static section_t make_debris(magstate_t *state)
{
  u32 r8_obj;     /* the dead object (was r8) */
  u32 r9_piece;   /* the piece (was r9) */
  u32 r10_face;   /* face list pointer (was r10) */
  u32 sp_corners; /* the face's four vertex indices (was sp) */
  u32 r11_step;   /* debris_count step (was r11) */
  u32 lr_count;   /* debris_count (was lr) */
  u32 corner[4];  /* the corners' vertices (was r0-r3) */
  u32 r11_off;    /* offset to the array at +8 (was r11) */
  int c;          /* corner */
  int k;          /* coordinate */
  u32 sum[3];     /* the corners' sum (was r4-r6) */
  u32 r11_dst;    /* where to write in the piece (was r11) */
  u32 r7_colour;  /* the face's colour (was r7) */
  u32 sp_word;    /* the face's third word (was sp) */
  s32 c_m[3];     /* the centre as floats (was r0, r2, r4) */
  s32 c_e[3];     /* (was r1, r3, r5) */
  s32 r6_m;       /* velocity mantissa (was r6) */
  s32 r7_e;       /* (was r7) */
  u32 r0_life;    /* lifetime (was r0) */
  u32 sp_entry;   /* object table entry (was sp) */
  u32 r11_index;  /* the piece's index in the table (was r11) */

  r8_obj   = state->object;
  r9_piece = WS + ws_debris_pool;
  r10_face = r8_obj + ldr(state, r8_obj + 0x14);
  for (;;)
  {
    sp_corners = ldr(state, r10_face);
    r10_face  += 4;
    if (sp_corners == END_MARKER)
      break;
    r11_step = 1;
    if (ldr_ws(is_arm3) == 0)
    {
      r10_face  += 8;
      sp_corners = ldr(state, r10_face);
      r10_face  += 4;
      r11_step   = 2;
    }
    if (sp_corners == END_MARKER)
      break;
    lr_count = ldr_ws(debris_count);
    if ((s32) lr_count >= 0x46)
      break;
    str_ws(debris_count, lr_count + r11_step);
    while (ldrb(state, r9_piece + obj_ACTIVE) != 0)
      r9_piece += 0x1C4;

    /* The four corners of the face (12-byte vertices from +&D4). The
     * centre is their average, from the array at +8. */
    for (c = 0; c < 4; c++)
      corner[c] = r8_obj + 0xD4 + ((sp_corners >> (8 * c)) & 0xFF) * 12;
    r11_off = ldr(state, r8_obj + 8) - 0xD4;
    for (k = 0; k < 3; k++)
    {
      sum[k] = 0;
      for (c = 0; c < 4; c++)
        sum[k] += ldr(state, corner[c] + r11_off + (u32) k * 4);
    }

    /* The piece is the face alone: copy its corners and end the vertex
     * array, then leave three more arrays of four vertices, each ended,
     * at +8, +&10 and +&C. */
    r11_dst = r9_piece + 0xD4;
    for (c = 0; c < 4; c++)
      for (k = 0; k < 3; k++)
      {
        str(state, r11_dst, ldr(state, corner[c] + (u32) k * 4));
        r11_dst += 4;
      }
    str(state, r11_dst, END_MARKER);
    r11_dst += 4;
    str(state, r9_piece + 8, r11_dst - r9_piece);
    r11_dst += 0x30;
    str(state, r11_dst, END_MARKER);
    r11_dst += 4;
    str(state, r9_piece + 0x10, r11_dst - r9_piece);
    r11_dst += 0x30;
    str(state, r11_dst, END_MARKER);
    r11_dst += 4;
    str(state, r9_piece + 0xC, r11_dst - r9_piece);
    r11_dst += 0x30;
    str(state, r11_dst, END_MARKER);
    r11_dst += 4;
    str(state, r9_piece + 0x14, r11_dst - r9_piece);

    /* Face list (+&14): the face as corners 0, 1, 2, 3 in its colour, then
     * as 1, 0, 3, 2 with bit 24 set in the colour word, then the end. */
    r7_colour = ldr(state, r10_face) & 0xFF;
    sp_word   = ldr(state, r10_face + 4);
    r10_face += 8;
    str(state, r11_dst, 0x03020100u);
    str(state, r11_dst + 4, r7_colour);
    str(state, r11_dst + 8, sp_word);
    str(state, r11_dst + 12, 0x02030001u);
    str(state, r11_dst + 16, r7_colour | 0x1000000u);
    str(state, r11_dst + 20, sp_word);
    str(state, r11_dst + 24, END_MARKER);

    /* The piece starts at the object's position. Its velocity is the
     * object's plus half the face's centre. */
    for (k = 0; k < 3; k++)
    {
      itof(asr_reg((s32) sum[k], 2), &c_m[k], &c_e[k]);
      c_e[k]++;
    }
    for (k = 0; k < 6; k++)
      str(state,
          r9_piece + obj_POSITION + (u32) k * 4,
          ldr(state, r8_obj + obj_POSITION + (u32) k * 4));
    for (k = 0; k < 3; k++)
    {
      ldrf(state, r8_obj + obj_VELOCITY + (u32) k * 8, &r6_m, &r7_e);
      fadd(&r6_m, &r7_e, c_m[k], c_e[k]);
      strf(state, r9_piece + obj_VELOCITY + (u32) k * 8, r6_m, r7_e);
    }

    /* Lifetime (shield) 20-51 from the face pointer, rotated by itself.
     * Conv: the original loads rng first, then overwrites it. */
    r0_life = r10_face >> 2;
    r0_life = ror_reg(r0_life, r0_life);
    str(state, r9_piece + obj_SHIELD, (r0_life >> 27) + 0x14);

    /* No turn; the object's matrix. */
    str(state, r9_piece + obj_PITCH, 0);
    str(state, r9_piece + obj_ROLL, 0);
    str(state, r9_piece + obj_YAW, 0);
    for (k = 0; k < 18; k++)
      str(state,
          r9_piece + obj_MATRIX + (u32) k * 4,
          ldr(state, r8_obj + obj_MATRIX + (u32) k * 4));

    /* Type &20, active, at the end of the debris list and the object
     * table; +&20 is its index in the table. */
    strb(state, r9_piece + obj_TYPE, 0x20);
    strb(state, r9_piece + obj_ACTIVE, 1);
    list_append(state, WS + ws_debris, r9_piece);
    r11_index = 0;
    for (sp_entry = WS + ws_objects;
         ldr(state, sp_entry) != END_MARKER;
         sp_entry += 4)
      r11_index++;
    str(state, sp_entry, r9_piece);
    str(state, sp_entry + 4, END_MARKER);
    str(state, r9_piece + 0x20, r11_index);

    r9_piece += 0x1C4;
  }

  return section_MAKE_DROP;
}

/**
 * $10F1C: Leave a drop
 *
 * In a game, an object with a drop type at byte +&1F (not 0 or &FF) leaves
 * a free object of that type where it died, such as a power-up. It copies
 * the position, matrix and velocity, gets random pitch and yaw rates and
 * full shield, and joins the enemies list.
 *
 * \return The next section: object_remove.
 */
static section_t make_drop(magstate_t *state)
{
  u32 r8_obj;  /* the dead object (was r8) */
  u32 r0_type; /* the drop's type (was r0) */
  u32 r9_drop; /* the drop (was r9) */
  u32 r0_rng;  /* rng, rotated (was r0) */

  r8_obj  = state->object;
  r0_type = ldrb(state, r8_obj + 0x1F);
  if (r0_type == 0 || r0_type == 0xFF || ldr_ws(game_state) != 1)
    return section_OBJECT_REMOVE;
  r9_drop = find_free(state, r0_type);
  if (r9_drop == END_MARKER)
    return section_OBJECT_REMOVE;

  object_copy(state, r9_drop, r8_obj);
  r0_rng = ror(ldr_ws(rng), 3);
  str(state, r9_drop + obj_PITCH, (u32) asr_reg((s32) r0_rng, 21));
  r0_rng = ror(r0_rng, 3);
  str(state, r9_drop + obj_YAW, (u32) asr_reg((s32) r0_rng, 21));
  str(state, r9_drop + obj_SHIELD, ldr(state, r9_drop + obj_STRENGTH));
  strb(state, r9_drop + obj_ACTIVE, 1);
  list_append(state, WS + ws_enemies, r9_drop);

  return section_OBJECT_REMOVE;
}

/**
 * $10FE4: Remove the dead object
 *
 * Makes the object inactive and takes it out of its list: enemies (types
 * &0x), rocks (&1x) or active (the rest).
 *
 * \return The next section: move_objects, at the same index.
 */
static section_t object_remove(magstate_t *state)
{
  u32 r8_obj;   /* the dead object (was r8) */
  u32 r0_class; /* its type's top nibble (was r0) */
  u32 sp_entry; /* list entry (was sp) */
  u32 r0_next;  /* the next entry (was r0) */

  r8_obj = state->object;
  strb(state, r8_obj + obj_ACTIVE, 0);
  r0_class = ldrb(state, r8_obj + obj_TYPE) >> 4;
  if (r0_class == 0)
    sp_entry = WS + ws_enemies;
  else if (r0_class == 1)
    sp_entry = WS + ws_rocks;
  else
    sp_entry = WS + ws_active;

  for (; ldr(state, sp_entry) != END_MARKER; sp_entry += 4)
  {
    if (ldr(state, sp_entry) != r8_obj)
      continue;
    do
    {
      r0_next = ldr(state, sp_entry + 4);
      str(state, sp_entry, r0_next);
      sp_entry += 4;
    }
    while (r0_next != END_MARKER);
    break;
  }

  return section_MOVE_OBJECTS;
}

/**
 * $11048: The object is alive
 *
 * Drag: velocity x= (&E000, &10) (0.875), or (&FF00, &10) (0.996) for rocks.
 * Debris and shots keep their speed, and a very small component (exponent
 * > &19) is left as it is. Then position += velocity. Debris, shots and
 * power-ups lose 1 shield a frame. The special (&31) lives for its timer
 * (+&1A), then gets shield -2.
 *
 * \return The next section: collide_enemies for the player's side,
 * collide_rocks for the enemies, or steer.
 */
static section_t object_alive(magstate_t *state)
{
  u32 r8_obj;    /* the object (was r8) */
  u32 sp_type;   /* its type (was sp, then r10) */
  s32 r10_drag;  /* drag mantissa (was r10) */
  int i;         /* loop counter */
  s32 r0_m;      /* velocity mantissa (was r0, r2, r4) */
  s32 r1_e;      /* (was r1, r3, r5) */
  s32 r6_m;      /* position mantissa (was r6, r9, r11) */
  s32 r7_e;      /* (was r7, r10, sp) */
  u32 sp_class;  /* the type's top nibble (was sp) */
  u32 r11_shield; /* shield (was r11) */
  s32 r6_timer;  /* the special's timer (was r6) */

  r8_obj  = state->object;
  sp_type = ldrb(state, r8_obj + obj_TYPE);
  for (i = 0; i < 3; i++)
  {
    ldrf(state, r8_obj + obj_VELOCITY + (u32) i * 8, &r0_m, &r1_e);
    if (sp_type != 0x20 && (sp_type & 0xF) != 0xF && r1_e <= 0x19)
    {
      r10_drag = (sp_type >> 4) == 1 ? 0xFF00 : 0xE000;
      fmulsp(&r0_m, &r1_e, r10_drag, 0x10);
      strf(state, r8_obj + obj_VELOCITY + (u32) i * 8, r0_m, r1_e);
    }

    /* Position += velocity. */
    ldrf(state, r8_obj + obj_POSITION + (u32) i * 8, &r6_m, &r7_e);
    fadd(&r0_m, &r1_e, r6_m, r7_e);
    strf(state, r8_obj + obj_POSITION + (u32) i * 8, r0_m, r1_e);
  }

  /* Lifetimes. */
  sp_class   = sp_type >> 4;
  r11_shield = ldr(state, r8_obj + obj_SHIELD);
  if (sp_class == 2)
    r11_shield--;
  if ((sp_type & 0xF) == 0xF)
    r11_shield--;
  if (sp_type >= 0xA && sp_type < 0xF)
    r11_shield--;
  str(state, r8_obj + obj_SHIELD, r11_shield);
  if (sp_class == 2)
    return section_STEER;

  if (sp_type == 0x31)
  {
    r6_timer = (s32) ldrb(state, r8_obj + 0x1A) - 1;
    if (r6_timer >= 0)
      strb(state, r8_obj + 0x1A, (u8) r6_timer);
    else
      str(state, r8_obj + obj_SHIELD, (u32) -2);
  }

  /* Type 6 does not collide for 7 frames after it lays a rock (reload
   * +&2C > period +&30 - 7), so that its rock does not hit it. */
  if (sp_type == 6 &&
      (s32) ldr(state, r8_obj + 0x2C) > (s32) ldr(state, r8_obj + 0x30) - 7)
    return section_STEER;

  /* Debris does not collide, and rocks are tested against others but not
   * the other way about. */
  if (sp_class == 0)
    return section_COLLIDE_ROCKS;
  if (sp_class == 1)
    return section_STEER;
  return section_COLLIDE_ENEMIES;
}

/**
 * Add two positive floats by aligning their exponents, as the original does
 * inline for sums that cannot be negative (radii and squares).
 *
 * The smaller value is shifted right to the larger value's exponent. A carry
 * into bit 16 shifts the sum right once.
 *
 * \param[in,out] m  The first mantissa, then the sum's.
 * \param[in,out] e  The first exponent, then the sum's.
 * \param[in]     m2 The second mantissa.
 * \param[in]     e2 The second exponent.
 */
static void falign_add(s32 *m, s32 *e, s32 m2, s32 e2)
{
  s32 d; /* exponent difference (was the first exponent register) */

  d = *e - e2;
  if (d < 0)
  {
    *m += asr_reg(m2, (u32) -d);
  }
  else
  {
    *m = m2 + asr_reg(*m, (u32) d);
    *e = e2;
  }
  if (*m & 0x10000)
  {
    *m = asr_reg(*m, 1);
    (*e)--;
  }
}

/**
 * Are two objects close enough to hit?
 *
 * The radius r is the sum of the two radii (+&40, floats): align the
 * exponents and add the mantissas. A hit needs |position difference| <= r
 * on each axis: a box test, not a sphere. The compare looks at the
 * exponents first (a bigger exponent is a smaller number), then the
 * mantissas.
 *
 * Conv: the original inlines this twice, with the object's position still
 * in r0-r5 from the move. The port reads it again.
 *
 * \param[in] state  The game.
 * \param[in] r8_obj The moving object. (was r8)
 * \param[in] r9_obj The other object. (was r9)
 *
 * \return Non-zero for a hit.
 */
static int box_hit(magstate_t *state, u32 r8_obj, u32 r9_obj)
{
  s32 r10_m; /* r8's radius mantissa, then the difference (was r10) */
  s32 r11_e; /* (was r11) */
  s32 r6_m;  /* r9's radius mantissa, then the sum (was r6) */
  s32 r7_e;  /* (was r7) */
  int i;     /* loop counter */
  s32 r0_m;  /* r8's position mantissa (was r0) */
  s32 r1_e;  /* (was r1) */

  ldrf(state, r8_obj + 0x40, &r10_m, &r11_e);
  ldrf(state, r9_obj + 0x40, &r6_m, &r7_e);
  falign_add(&r6_m, &r7_e, r10_m, r11_e);

  for (i = 0; i < 3; i++)
  {
    ldrf(state, r9_obj + obj_POSITION + (u32) i * 8, &r10_m, &r11_e);
    ldrf(state, r8_obj + obj_POSITION + (u32) i * 8, &r0_m, &r1_e);
    r10_m = negm(r10_m);
    fadd(&r10_m, &r11_e, r0_m, r1_e);
    if (r10_m < 0)
      r10_m = negm(r10_m);
    if (r7_e > r11_e || (r7_e == r11_e && r10_m > r6_m))
      return 0;
  }
  return 1;
}

/**
 * Kick the player's ship off course after a hit.
 *
 * Yaw rate += +/-(&64 + rng / 2^21), kept only while it stays below &600 in
 * size. With the mouse (ship 0), moves the mouse to match the rates (OS_Word
 * &15 3, with x = yaw x 4 and y = pitch x 4 as 16-bit values). Flashes.
 *
 * Conv: quirk preserved: the mouse takes the new yaw even when the rate
 * keeps the old one. The original inlines this twice.
 *
 * \param[in] state  The game.
 * \param[in] r8_obj The ship. (was r8)
 */
static void ship_kick(magstate_t *state, u32 r8_obj)
{
  s32 r0_kick; /* the kick (was r0) */
  s32 r2_yaw;  /* the new yaw rate (was r2) */
  u32 r3_size; /* its size (was r3) */
  u32 r2_x;    /* mouse x (was r2) */
  u32 r3_y;    /* mouse y (was r3) */
  u32 r1_block; /* OS_Word block (was r1) */

  r0_kick = asr_reg((s32) ldr_ws(rng), 21);
  r0_kick += r0_kick >= 0 ? 0x64 : -0x64;
  r2_yaw  = (s32) (ldr(state, r8_obj + obj_YAW) + (u32) r0_kick);
  r3_size = r2_yaw < 0 ? 0u - (u32) r2_yaw : (u32) r2_yaw;
  if ((s32) r3_size < 0x600)
    str(state, r8_obj + obj_YAW, (u32) r2_yaw);

  if (ldr_ws(ship) == 0)
  {
    /* The original takes the size, shifts it left 18 and puts the sign
     * back, then shifts right 16: the bottom 16 bits of the value x 4. */
    r2_x     = ((u32) r2_yaw << 18) >> 16;
    r3_y     = (ldr(state, r8_obj + obj_PITCH) << 18) >> 16;
    r1_block = WS + ws_scratch;
    strb(state, r1_block, 3);
    strb(state, r1_block + 1, (u8) r2_x);
    strb(state, r1_block + 2, (u8) (r2_x >> 8));
    strb(state, r1_block + 3, (u8) r3_y);
    strb(state, r1_block + 4, (u8) (r3_y >> 8));
    os_word(state, 0x15, r1_block);
  }

  str_ws(flash, 6);
}

/**
 * $11394: Collisions of the player's side against the enemies
 *
 * Each hit costs each object the other's damage (+&38) from its shield.
 * If the player's ship touches a power-up (type &A-&E) it collects it: the
 * power-up gets shield -&FA (gone without an explosion), the tune restarts
 * and sounds+&10 plays on voices 2 and 3. Anything else that hits the ship
 * plays sounds+&C on voice 3 and kicks it.
 *
 * \return The next section: next_object if the object's shield went below
 * 0, else collide_rocks.
 */
static section_t collide_enemies(magstate_t *state)
{
  u32 r8_obj;   /* the object (was r8) */
  u32 lr_entry; /* enemies list entry (was lr) */
  u32 r9_obj;   /* the enemy (was r9) */
  u32 r10_shield; /* shield (was r10) */
  u32 r10_type; /* the enemy's type (was r10) */

  r8_obj = state->object;
  for (lr_entry = WS + ws_enemies; ; lr_entry += 4)
  {
    r9_obj = ldr(state, lr_entry);
    if (r9_obj == END_MARKER)
      return section_COLLIDE_ROCKS;
    if (!box_hit(state, r8_obj, r9_obj))
      continue;

    str(state,
        r9_obj + obj_SHIELD,
        ldr(state, r9_obj + obj_SHIELD) - ldr(state, r8_obj + 0x38));
    r10_shield = ldr(state, r8_obj + obj_SHIELD) - ldr(state, r9_obj + 0x38);
    str(state, r8_obj + obj_SHIELD, r10_shield);
    if ((s32) r10_shield < 0)
      return section_NEXT_OBJECT;

    if (ldrb(state, r8_obj + obj_TYPE) != 0x30)
      continue;
    r10_type = ldrb(state, r9_obj + obj_TYPE);
    if (r10_type < 0xA || r10_type == 0xF)
    {
      dsym_play_instr_packed(state, 3, ldr_ws(sounds + 0xC), 5, 1);
      ship_kick(state, r8_obj);
      continue;
    }

    str(state, r9_obj + obj_SHIELD, (u32) -0xFA);
    dsym_call(state, DSym_TuneControl, 0, 0, 0);
    dsym_play_instr_packed(state, 2, ldr_ws(sounds + 0x10), 5, 1);
    dsym_play_instr_packed(state, 3, ldr_ws(sounds + 0x10), 5, 1);
    switch (r10_type)
    {
    case 0xA: /* rapid fire: halve the reload period */
      str(state, r8_obj + 0x30, ldr(state, r8_obj + 0x30) >> 1);
      strb_ws(got_rapid, 1);
      str_ws(rapid_time, 0x384);
      break;

    case 0xB: /* a life, paid when the message ends */
      strb_ws(got_life, 1);
      str_ws(message_time, 0x32);
      str_ws(message, 0xFFFFFFFFu);
      break;

    case 0xC: /* more thrust */
      str(state, r8_obj + obj_THRUST_E, 0xA);
      strb_ws(got_thrust, 1);
      str_ws(thrust_time, 0x384);
      break;

    case 0xD: /* specials, paid when the message ends */
      strb_ws(got_specials, 1);
      str_ws(message_time, 0x32);
      str_ws(message, 0xFFFFFFFFu);
      break;

    default:
      /* Conv: quirk preserved: any other type of &10 or more is
       * "collected" too (shield -&FA, tune and sound) with no effect. */
      break;

    case 0xE: /* the drone (object 7) joins, if not active already */
      /* The full game sets got_drone only when the drone joins. */
      if (!FULL)
        strb_ws(got_drone, 1);
      r9_obj = ldr_ws(objects + 0x1C);
      if (ldrb(state, r9_obj + obj_ACTIVE) != 0)
        break;
      if (FULL)
        strb_ws(got_drone, 1);
      str(state, r9_obj + obj_SHIELD, ldr(state, r9_obj + obj_STRENGTH));
      strb(state, r9_obj + obj_ACTIVE, 1);
      list_append(state, WS + ws_active, r9_obj);
      break;
    }
  }
}

/**
 * $1184C: Collisions against the rocks
 *
 * The same damage exchange. A shot (&3F) that hits plays sounds+&4 on voice
 * 1. A rock that hits the player's ship kicks it, without a sound.
 *
 * \return The next section: next_object if the object's shield went below
 * 0, else steer.
 */
static section_t collide_rocks(magstate_t *state)
{
  u32 r8_obj;   /* the object (was r8) */
  u32 lr_entry; /* rocks list entry (was lr) */
  u32 r9_obj;   /* the rock (was r9) */

  r8_obj = state->object;
  for (lr_entry = WS + ws_rocks; ; lr_entry += 4)
  {
    r9_obj = ldr(state, lr_entry);
    if (r9_obj == END_MARKER)
      return section_STEER;
    if (!box_hit(state, r8_obj, r9_obj))
      continue;

    str(state,
        r9_obj + obj_SHIELD,
        ldr(state, r9_obj + obj_SHIELD) - ldr(state, r8_obj + 0x38));
    str(state,
        r8_obj + obj_SHIELD,
        ldr(state, r8_obj + obj_SHIELD) - ldr(state, r9_obj + 0x38));
    if (ldrb(state, r8_obj + obj_TYPE) == 0x3F)
      dsym_play_instr_packed(state, 1, ldr_ws(sounds + 4), 5, 1);
    if ((s32) ldr(state, r8_obj + obj_SHIELD) < 0)
      return section_NEXT_OBJECT;
    if (ldrb(state, r8_obj + obj_TYPE) == 0x30)
      ship_kick(state, r8_obj);
  }
}

/**
 * A dot product as an integer: the row times the vector, x then y then z,
 * then the mantissa shifted right by the exponent.
 *
 * Conv: the original inlines this four times. As in the original a negative
 * exponent shifts by 32 or more, which leaves only the sign.
 *
 * \param[in] state The game.
 * \param[in] row   Address of a matrix row (three floats). (was lr)
 * \param[in] vec   Address of the vector (three floats). (was sp)
 *
 * \return The integer. (was r9 or r10)
 */
static s32 dot_int(magstate_t *state, u32 row, u32 vec)
{
  s32 r6_m;  /* a product's mantissa (was r6) */
  s32 r7_e;  /* (was r7) */
  s32 r0_m;  /* the vector's component (was r0, r2, r4) */
  s32 r1_e;  /* (was r1, r3, r5) */
  s32 r10_m; /* the sum's mantissa (was r10) */
  s32 r11_e; /* (was r11) */

  ldrf(state, row, &r6_m, &r7_e);
  ldrf(state, vec, &r0_m, &r1_e);
  fmulsp(&r6_m, &r7_e, r0_m, r1_e);
  ldrf(state, row + 8, &r10_m, &r11_e);
  ldrf(state, vec + 8, &r0_m, &r1_e);
  fmulsp(&r10_m, &r11_e, r0_m, r1_e);
  fadd(&r10_m, &r11_e, r6_m, r7_e);
  ldrf(state, row + 16, &r6_m, &r7_e);
  ldrf(state, vec + 16, &r0_m, &r1_e);
  fmulsp(&r6_m, &r7_e, r0_m, r1_e);
  fadd(&r10_m, &r11_e, r6_m, r7_e);
  return asr_reg(r10_m, (u32) r11_e);
}

/**
 * Add a scaled third row to an object's velocity: velocity += row3 x
 * (m, e), each component by FMULSP then FADD.
 *
 * \param[in] state The game.
 * \param[in] obj   The object. (was r8 or r9)
 * \param[in] m     The scale's mantissa. (was r10 or sp)
 * \param[in] e     The scale's exponent. (was r11 or lr)
 */
static void push_forward(magstate_t *state, u32 obj, s32 m, s32 e)
{
  int i;    /* loop counter */
  s32 r0_m; /* the row's component (was r0) */
  s32 r1_e; /* (was r1) */
  s32 r2_m; /* the velocity's component (was r2) */
  s32 r3_e; /* (was r3) */

  for (i = 0; i < 3; i++)
  {
    ldrf(state, obj + obj_MATRIX + 0x30 + (u32) i * 8, &r0_m, &r1_e);
    fmulsp(&r0_m, &r1_e, m, e);
    ldrf(state, obj + obj_VELOCITY + (u32) i * 8, &r2_m, &r3_e);
    fadd(&r2_m, &r3_e, r0_m, r1_e);
    strf(state, obj + obj_VELOCITY + (u32) i * 8, r2_m, r3_e);
  }
}

/**
 * Clamp a special's turn rate to +/-&200, and make it at least &FA either
 * way, so that the special always turns.
 */
static s32 special_rate(s32 rate)
{
  s32 r11_size; /* its size (was r11) */

  if (rate > 0x200)
    rate = 0x200;
  if (rate < -0x200)
    rate = -0x201;
  r11_size = rate < 0 ? -rate : rate;
  if (r11_size <= 0xFA)
    rate = rate < 0 ? -0xFB : 0xFA;
  return rate;
}

/**
 * $12D20: Type 6 lays a rock
 *
 * When its reload is done and it faces the ship (|a| + |b| <= &12C), it
 * looks for a free big rock (&10) whose six following objects, its future
 * pieces, are free too. It plays sounds+&1C on voices 2 and 1 and
 * sounds+&20 on voice 0. The rock takes the layer's position, matrix and
 * velocity, gets full shield, joins the rocks list and is pushed forward by
 * the third row x (&FF00, 8), nearly 1/128, with no turn.
 *
 * Conv: quirk preserved: the search is two loops. The first takes the
 * first &10 that is free, then checks six objects after it. If any check
 * fails the second loop goes on from the object that failed. It gives up at
 * the next &10 if that one is busy or any of the seven (not six) objects
 * after it is busy.
 *
 * Conv: the checks read past the end of the table when a &10 is near its
 * end. The port gives up there instead.
 *
 * \param[in] state  The game.
 * \param[in] r8_obj The layer. (was r8)
 * \param[in] r9_a   Where the ship is across the nose. (was r9)
 * \param[in] r10_b  (was r10)
 */
static void lay_rock(magstate_t *state, u32 r8_obj, s32 r9_a, s32 r10_b)
{
  s32 r0_reload; /* the reload count (was r0) */
  u32 sp_entry;  /* object table entry (was sp) */
  u32 r9_rock;   /* the rock (was r9) */
  int i;         /* loop counter */
  u32 r10_piece; /* one of the pieces (was r10) */
  int second;    /* in the second loop */
  int n;         /* pieces to check */
  u32 r5_param;  /* what r5 holds: rel_pos's z exponent (was r5) */

  r0_reload = (s32) ldr(state, r8_obj + 0x2C) - 1;
  str(state, r8_obj + 0x2C, (u32) r0_reload);
  if (r0_reload >= 0)
    return;
  if ((r9_a < 0 ? -r9_a : r9_a) + (r10_b < 0 ? -r10_b : r10_b) > 0x12C)
    return;
  str(state, r8_obj + 0x2C, ldr(state, r8_obj + 0x30));

  sp_entry = WS + ws_objects;
  second   = 0;
  for (;;)
  {
    do
    {
      r9_rock   = ldr(state, sp_entry);
      sp_entry += 4;
      if (r9_rock == END_MARKER)
        return;
    }
    while (ldrb(state, r9_rock + obj_TYPE) != 0x10);

    if (ldrb(state, r9_rock + obj_ACTIVE) != 0)
    {
      if (second)
        return;
      second = 1;
      continue;
    }

    n = second ? 7 : 6;
    for (i = 0; i < n; i++)
    {
      r10_piece = ldr(state, sp_entry);
      sp_entry += 4;
      if (r10_piece == END_MARKER)
        return;
      if (ldrb(state, r10_piece + obj_ACTIVE) != 0)
        break;
    }
    if (i == n)
      break;
    if (second)
      return;
    second = 1;
  }

  /* Conv: r5 is not set here: it is rel_pos's z exponent from the dot
   * products. r6 is passed as 1. */
  r5_param = ldr_ws(rel_pos + 0x14);
  dsym_play_instr_packed(state, 2, ldr_ws(sounds + 0x1C), r5_param, 1);
  dsym_play_instr_packed(state, 1, ldr_ws(sounds + 0x1C), r5_param, 1);
  dsym_play_instr_packed(state, 0, ldr_ws(sounds + 0x20), r5_param, 1);
  object_copy(state, r9_rock, r8_obj);
  str(state, r9_rock + obj_SHIELD, ldr(state, r9_rock + obj_STRENGTH));
  strb(state, r9_rock + obj_ACTIVE, 1);
  list_append(state, WS + ws_rocks, r9_rock);
  push_forward(state, r9_rock, 0xFF00, 8);
  str(state, r9_rock + obj_PITCH, 0);
  str(state, r9_rock + obj_YAW, 0);
}

/**
 * $13238: An enemy fires, if aimed (|a| + |b| <= &1F4) and reloaded
 *
 * The shot is a free type &F. Its sound is sounds+&18 on voice 2, or voice
 * 0 on levels 13, 15 and 17. The shot takes the firer's position, matrix
 * and velocity. Its shield is &19 from types 3 and 5, else its own
 * strength. It joins the enemies list, and its velocity gains the third row
 * / 512, with no turn.
 */
static void enemy_fire(magstate_t *state, u32 r8_obj, s32 r9_a, s32 r10_b)
{
  s32 r0_reload; /* the reload count (was r0) */
  u32 r9_shot;   /* the shot (was r9) */
  u32 r0_voice;  /* (was r0) */
  u32 r3_level;  /* (was r3) */
  u32 r1_type;   /* the firer's type (was r1) */
  int i;         /* loop counter */
  s32 r0_m;      /* the row's component (was r0) */
  s32 r1_e;      /* (was r1) */
  s32 r2_m;      /* the velocity's component (was r2) */
  s32 r3_e;      /* (was r3) */

  if ((r9_a < 0 ? -r9_a : r9_a) + (r10_b < 0 ? -r10_b : r10_b) > 0x1F4)
    return;
  r0_reload = (s32) ldr(state, r8_obj + 0x2C) - 1;
  str(state, r8_obj + 0x2C, (u32) r0_reload);
  if (r0_reload >= 0)
    return;
  str(state, r8_obj + 0x2C, ldr(state, r8_obj + 0x30));

  r9_shot = find_free(state, 0xF);
  if (r9_shot == END_MARKER)
    return;

  r3_level = ldr_ws(level);
  r0_voice = (r3_level == 0xD || r3_level == 0xF || r3_level == 0x11) ? 0 : 2;
  /* Conv: r6 is what the dot products left; passed as 1. */
  dsym_play_instr_packed(state, r0_voice, ldr_ws(sounds + 0x18), 8, 1);

  object_copy(state, r9_shot, r8_obj);
  r1_type = ldrb(state, r8_obj + obj_TYPE);
  str(state,
      r9_shot + obj_SHIELD,
      (r1_type == 5 || r1_type == 3) ? 0x19
                                     : ldr(state, r9_shot + obj_STRENGTH));
  strb(state, r9_shot + obj_ACTIVE, 1);
  list_append(state, WS + ws_enemies, r9_shot);

  for (i = 0; i < 3; i++)
  {
    ldrf(state, r9_shot + obj_MATRIX + 0x30 + (u32) i * 8, &r0_m, &r1_e);
    ldrf(state, r9_shot + obj_VELOCITY + (u32) i * 8, &r2_m, &r3_e);
    fadd(&r2_m, &r3_e, r0_m, r1_e - 9);
    strf(state, r9_shot + obj_VELOCITY + (u32) i * 8, r2_m, r3_e);
  }
  str(state, r9_shot + obj_PITCH, 0);
  str(state, r9_shot + obj_YAW, 0);
}

/**
 * $13550: Thrust: velocity += third row x thrust (+&48, +&4C), and set the
 * thrust flag (+&1B) to 1.
 */
static void thrust(magstate_t *state, u32 r8_obj)
{
  strb(state, r8_obj + 0x1B, 1);
  push_forward(state,
               r8_obj,
               (s32) ldr(state, r8_obj + 0x48),
               (s32) ldr(state, r8_obj + obj_THRUST_E));
}

/**
 * $13238 then $13544: Fire if possible, then coast: the thrust flag (+&1B)
 * is 0.
 */
static void fire_and_coast(magstate_t *state, u32 r8_obj, s32 a, s32 b)
{
  enemy_fire(state, r8_obj, a, b);
  strb(state, r8_obj + 0x1B, 0);
}

/**
 * $19700: Type 7 launches fighters (full game)
 *
 * Each frame counts +&2C down; at -1 reloads it from +&30 and launches the
 * first inactive type 8 in the object table: it copies the launcher's
 * position, matrix and velocity, takes full strength, joins the enemies
 * and leaves backwards (velocity -= 256 x third row).
 *
 * \param[in]     state  The game.
 * \param[in]     r8_obj The launcher. (was r8)
 * \param[in,out] r9     r9 as left for enemy_fire: the last object
 *                        looked at, once the count runs out.
 * \param[in,out] r10    r10 as left for enemy_fire: the fighter + &D4,
 *                        once one is launched.
 */
static void launch_fighter(magstate_t *state, u32 r8_obj, s32 *r9, s32 *r10)
{
  s32 r0_count; /* +&2C less 1 (was r0) */
  u32 sp_entry; /* object table entry (was sp) */
  u32 r9_obj;   /* the fighter (was r9) */
  s32 r0_m;     /* third row's mantissa (was r0) */
  s32 r1_e;     /* third row's exponent (was r1) */
  s32 r2_m;     /* velocity's mantissa (was r2) */
  s32 r3_e;     /* velocity's exponent (was r3) */
  int i;

  r0_count = (s32) ldr(state, r8_obj + 0x2C) - 1;
  str(state, r8_obj + 0x2C, (u32) r0_count);
  if (r0_count >= 0)
    return;
  str(state, r8_obj + 0x2C, ldr(state, r8_obj + 0x30));

  sp_entry = WS + ws_objects;
  for (;;)
  {
    r9_obj = ldr(state, sp_entry);
    sp_entry += 4;
    *r9 = (s32) r9_obj;
    if (r9_obj == END_MARKER)
      return;
    if (ldrb(state, r9_obj + obj_ACTIVE) == 0 &&
        ldrb(state, r9_obj + obj_TYPE) == 8)
      break;
  }

  for (i = 0; i < 24; i += 4)
    str(state, r9_obj + obj_POSITION + (u32) i,
        ldr(state, r8_obj + obj_POSITION + (u32) i));
  for (i = 0; i < 72; i += 4)
    str(state, r9_obj + obj_MATRIX + (u32) i,
        ldr(state, r8_obj + obj_MATRIX + (u32) i));
  for (i = 0; i < 24; i += 4)
    str(state, r9_obj + obj_VELOCITY + (u32) i,
        ldr(state, r8_obj + obj_VELOCITY + (u32) i));
  str(state, r9_obj + obj_SHIELD, ldr(state, r9_obj + obj_STRENGTH));
  strb(state, r9_obj + obj_ACTIVE, 1);
  list_append(state, WS + ws_enemies, r9_obj);

  for (i = 0; i < 3; i++)
  {
    ldrf(state, r9_obj + obj_MATRIX + 0x30 + (u32) i * 8, &r0_m, &r1_e);
    ldrf(state, r9_obj + obj_VELOCITY + (u32) i * 8, &r2_m, &r3_e);
    fadd(&r2_m, &r3_e, negm(r0_m), r1_e - 8);
    strf(state, r9_obj + obj_VELOCITY + (u32) i * 8, r2_m, r3_e);
  }
  *r10 = (s32) (r9_obj + obj_MATRIX + 0x48);
}

/**
 * $12800: Enemies (types 0-9, not 4) steer towards the ship
 *
 * a = rel_pos . first row and b = rel_pos . second row, as integers: where
 * the ship lies across the enemy's nose.
 *
 * Types 5 and 6, and type 3 when near (dist2 exponent >= -&A), stop
 * turning, then turn only when off by more than &64 (yaw) or &3C (pitch).
 * The others turn every frame: yaw += +/-turn (+&34) and pitch += -/+turn/2,
 * each then halved, so the rates ease in. Type 3 when far thrusts with
 * &A000.
 *
 * Then: type 3 keeps its distance, type 6 lays rocks, type 5 fires unless
 * far or facing away, and the others fire when near (dist2 exponent >= -6),
 * else thrust.
 */
static void steer_enemy(magstate_t *state, u32 r8_obj, u32 r0_type)
{
  s32 r9_a;      /* (was r9) */
  s32 r10_b;     /* (was r10) */
  s32 dist2_e;   /* dist2's exponent (was r1) */
  s32 r0_turn;   /* the turn rate (was r0) */
  s32 r2;        /* the last rate stored, as r2 (was r2) */
  s32 r1_step;   /* (was r1) */

  r9_a    = dot_int(state, r8_obj + obj_MATRIX, WS + ws_rel_pos);
  r10_b   = dot_int(state, r8_obj + obj_MATRIX + 0x18, WS + ws_rel_pos);
  dist2_e = (s32) ldr_ws(dist2 + 4);
  r0_turn = (s32) ldr(state, r8_obj + 0x34);

  if (r0_type != 5 && r0_type != 6 && !(r0_type == 3 && dist2_e >= -0xA))
  {
    if (r0_type == 3)
      str(state, r8_obj + 0x48, 0xA000);
    r2 = (s32) ldr(state, r8_obj + obj_YAW) + (r9_a < 0 ? -r0_turn : r0_turn);
    str(state, r8_obj + obj_YAW, (u32) asr_reg(r2, 1));
    r1_step = asr_reg(r0_turn, 1);
    if (r10_b >= 0)
      r1_step = -r1_step;
    r2 = (s32) ldr(state, r8_obj + obj_PITCH) + r1_step;
    str(state, r8_obj + obj_PITCH, (u32) asr_reg(r2, 1));
    if (FULL && r0_type == 7)
      launch_fighter(state, r8_obj, &r9_a, &r10_b);
    if (dist2_e < -6)
      thrust(state, r8_obj);
    else
      fire_and_coast(state, r8_obj, r9_a, r10_b);
    return;
  }

  /* $12CB4: stop, then turn only when well off. r2 keeps rel_pos's y
   * mantissa unless a rate is stored. */
  r2 = (s32) ldr_ws(rel_pos + 8);
  str(state, r8_obj + obj_YAW, 0);
  str(state, r8_obj + obj_PITCH, 0);
  if ((r9_a < 0 ? -r9_a : r9_a) >= 0x64)
  {
    r2 = asr_reg(r9_a < 0 ? -r0_turn : r0_turn, 1);
    str(state, r8_obj + obj_YAW, (u32) r2);
  }
  else if ((r10_b < 0 ? -r10_b : r10_b) >= 0x3C)
  {
    r2 = asr_reg(r10_b >= 0 ? -r0_turn : r0_turn, 1);
    str(state, r8_obj + obj_PITCH, (u32) r2);
  }

  if (r0_type == 3)
  {
    /* $131EC: thrust forward when far (dist2 exponent < -9), backward when
     * near. Conv: quirk preserved: at exactly -9 it stores whatever r2
     * holds as the thrust, then fires. */
    if (dist2_e < -9)
      r2 = 0xA000;
    else if (dist2_e > -9)
      r2 = ~0xA000;
    str(state, r8_obj + 0x48, (u32) r2);
    if (dist2_e == -9)
      fire_and_coast(state, r8_obj, r9_a, r10_b);
    else
      thrust(state, r8_obj);
    return;
  }

  if (r0_type == 6)
  {
    lay_rock(state, r8_obj, r9_a, r10_b);
    return;
  }

  /* $1320C: type 5. No shot when far (exponent < -&D), or when the third
   * row's y has the other sign to the thrust and is not tiny (exponent below
   * &13). */
  if (dist2_e < -0xD)
    return;
  if ((s32) (ldr(state, r8_obj + 0xC4) ^ ldr(state, r8_obj + 0x48)) < 0 &&
      (s32) ldr(state, r8_obj + 0xC8) < 0x13)
    return;
  fire_and_coast(state, r8_obj, r9_a, r10_b);
}

/**
 * $11BCC: Steering
 *
 * rel_pos = object - the player's ship, and dist2 = |rel_pos|^2 (1.0 for a
 * ship, class 3). Debris and shots do not steer. The magnet pulls every rock
 * towards the ship: velocity -= rel_pos x 2^-11. The special (&31) steers
 * towards the target object and always thrusts.
 *
 * \return The next section: object_draw.
 */
static section_t steer(magstate_t *state)
{
  u32 r8_obj;   /* the object (was r8) */
  u32 r9_ship;  /* object 0, the player's ship (was r9) */
  int i;        /* loop counter */
  s32 r0_m;     /* (was r0, r2, r4) */
  s32 r1_e;     /* (was r1, r3, r5) */
  s32 r10_m;    /* (was r10) */
  s32 r11_e;    /* (was r11) */
  s32 sq_m[3];  /* the squares (was r0, r2, r4) */
  s32 sq_e[3];  /* (was r1, r3, r5) */
  u32 r0_type;  /* (was r0) */
  u32 r1_class; /* (was r1) */
  s32 r2_m;     /* velocity (was r2) */
  s32 r3_e;     /* (was r3) */
  u32 r9_target; /* the special's target (was r9) */
  s32 r9_a;     /* (was r9) */
  s32 r10_b;    /* (was r10) */

  r8_obj  = state->object;
  r9_ship = ldr_ws(objects);
  for (i = 0; i < 3; i++)
  {
    ldrf(state, r8_obj + obj_POSITION + (u32) i * 8, &r0_m, &r1_e);
    ldrf(state, r9_ship + obj_POSITION + (u32) i * 8, &r10_m, &r11_e);
    fadd(&r0_m, &r1_e, negm(r10_m), r11_e);
    strf(state, WS + ws_rel_pos + (u32) i * 8, r0_m, r1_e);
    fsquare(r0_m < 0 ? negm(r0_m) : r0_m, r1_e, &sq_m[i], &sq_e[i]);
  }

  r0_type = ldrb(state, r8_obj + obj_TYPE);
  if ((r0_type >> 4) == 3)
  {
    sq_m[0] = 0x8000;
    sq_e[0] = 0xF;
  }
  else
  {
    falign_add(&sq_m[0], &sq_e[0], sq_m[1], sq_e[1]);
    falign_add(&sq_m[0], &sq_e[0], sq_m[2], sq_e[2]);
  }
  strf(state, WS + ws_dist2, sq_m[0], sq_e[0]);

  r1_class = r0_type >> 4;
  if (r1_class == 2 || (r0_type & 0xF) == 0xF)
    return section_OBJECT_DRAW;

  if (r1_class == 1)
  {
    for (i = 0; i < 3; i++)
    {
      ldrf(state, WS + ws_rel_pos + (u32) i * 8, &r0_m, &r1_e);
      r0_m = negm(r0_m);
      fmulsp(&r0_m, &r1_e, 0x8000, 0x1A);
      ldrf(state, r8_obj + obj_VELOCITY + (u32) i * 8, &r2_m, &r3_e);
      fadd(&r2_m, &r3_e, r0_m, r1_e);
      strf(state, r8_obj + obj_VELOCITY + (u32) i * 8, r2_m, r3_e);
    }
    return section_OBJECT_DRAW;
  }

  if (r0_type == 0x31)
  {
    /* target_rel = target - special. */
    r9_target = ldr(state, WS + ws_objects + ldr_ws(target) * 4);
    for (i = 0; i < 3; i++)
    {
      ldrf(state, r8_obj + obj_POSITION + (u32) i * 8, &r0_m, &r1_e);
      ldrf(state, r9_target + obj_POSITION + (u32) i * 8, &r2_m, &r3_e);
      r0_m = negm(r0_m);
      fadd(&r0_m, &r1_e, r2_m, r3_e);
      strf(state, WS + ws_target_rel + (u32) i * 8, r0_m, r1_e);
    }
    r9_a  = dot_int(state, r8_obj + obj_MATRIX, WS + ws_target_rel);
    r10_b = dot_int(state, r8_obj + obj_MATRIX + 0x18, WS + ws_target_rel);

    /* No yaw. Roll := -a/8 and pitch := b/8. */
    str(state, r8_obj + obj_YAW, 0);
    str(state, r8_obj + obj_ROLL, (u32) special_rate(asr_reg(negm(r9_a), 3)));
    str(state, r8_obj + obj_PITCH, (u32) special_rate(asr_reg(r10_b, 3)));
    thrust(state, r8_obj);
    return section_OBJECT_DRAW;
  }

  if (r1_class == 0 && r0_type < 0xA && r0_type != 4)
    steer_enemy(state, r8_obj, r0_type);
  return section_OBJECT_DRAW;
}

/** A float as an integer x 2^15: m asr (e - &F). */
static s32 fix15(magstate_t *state, u32 addr)
{
  s32 m; /* mantissa */
  s32 e; /* exponent */

  ldrf(state, addr, &m, &e);
  return asr_reg(m, (u32) (e - 0xF));
}

/**
 * A corner of a face: vertex number n of the projected array.
 *
 * \param[in]  state The game.
 * \param[in]  array The projected array (header +&10). (was sp)
 * \param[in]  n     The vertex number, a byte of the face's first word.
 * \param[out] v     x', y' and z.
 */
static void corner(magstate_t *state, u32 array, u32 n, s32 v[3])
{
  u32 r1_addr; /* (was r1) */

  r1_addr = array + (n & 0xFF) * 12;
  v[0]    = (s32) ldr(state, r1_addr);
  v[1]    = (s32) ldr(state, r1_addr + 4);
  v[2]    = (s32) ldr(state, r1_addr + 8);
}

/**
 * $13A64 (and $1731C): Add an object's visible faces to face_store
 *
 * Each face (list at header +&14, 12 bytes each: four vertex bytes, a
 * word with the face number in its top byte, and a light factor) is
 * tested. The shoelace sum of the four projected corners is twice the
 * signed area. A face with a sum below 0 faces away and is skipped, unless
 * a corner is nearer than z = &A. Each face that stays adds an entry to
 * face_store: the depth (the sum of the four z) and (face number << 16) +
 * the object's index (+&20).
 *
 * Conv: the original has this loop twice, in object_draw and in
 * object_transform.
 *
 * \param[in] state  The game.
 * \param[in] r8_obj The object or model. (was r8)
 */
static void faces_add(magstate_t *state, u32 r8_obj)
{
  u32 sp_in;      /* the projected array (was sp) */
  u32 lr_face;    /* the face (was lr) */
  u32 r11_index;  /* the object's index and face number (was r11) */
  u32 r10_store;  /* the last face_store entry (was r10) */
  u32 r0_corners; /* its four vertex bytes (was r0) */
  s32 v0[3];      /* the corners (was r2-r7) */
  s32 v1[3];
  s32 v2[3];
  s32 v3[3];
  int r9_near;    /* a corner is near (was r9) */
  s32 r12_depth;  /* sum of the z (was r12) */
  s32 r8_area;    /* twice the signed area (was r8) */

  sp_in     = r8_obj + ldr(state, r8_obj + 0x10);
  lr_face   = r8_obj + ldr(state, r8_obj + 0x14);
  r11_index = ldr(state, r8_obj + 0x20);
  r10_store = ldr_ws(face_list);
  for (;; lr_face += 12)
  {
    r0_corners = ldr(state, lr_face);
    if (r0_corners == END_MARKER)
      break;
    corner(state, sp_in, r0_corners, v0);
    corner(state, sp_in, r0_corners >> 8, v1);
    corner(state, sp_in, r0_corners >> 16, v2);
    corner(state, sp_in, r0_corners >> 24, v3);
    r9_near   = v0[2] < 0xA || v1[2] < 0xA || v2[2] < 0xA || v3[2] < 0xA;
    r12_depth = (s32) ((u32) v0[2] + (u32) v1[2] + (u32) v2[2] +
                       (u32) v3[2]);
    r8_area   = (s32) ((u32) (v0[0] - v1[0]) * (u32) (v0[1] + v1[1]) +
                       (u32) (v1[0] - v2[0]) * (u32) (v1[1] + v2[1]) +
                       (u32) (v2[0] - v3[0]) * (u32) (v2[1] + v3[1]) +
                       (u32) (v3[0] - v0[0]) * (u32) (v3[1] + v0[1]));
    if (r9_near)
      r8_area = 1;
    if (r8_area < 0)
      continue;

    r11_index  = (r11_index & 0xFFFF) +
                 ((ldr(state, lr_face + 4) >> 24) << 16);
    r10_store += 8;
    str(state, r10_store, (u32) r12_depth);
    str(state, r10_store + 4, r11_index);
  }
  str_ws(face_list, r10_store);
}

/**
 * $137F0: Draw the object
 *
 * A far object (dist2 exponent <= -&F) is not drawn, and a far power-up
 * (&A-&E) is removed. The player's ship (&30) is drawn only in a game.
 *
 * The object's arrays are at offsets in its header, each a list of x, y
 * and z integers that ends with END_MARKER:
 *
 * 1. Model to world: the matrix rows as integers x 2^15, then each model
 *    vertex (+&D4) times the matrix, into the array at header +8. Type 4
 *    is not turned.
 * 2. World to ship-relative: + rel_pos as integers, into the array at
 *    header +&C.
 * 3. Rotate by the camera matrix in place, then add view_y and view_z.
 * 4. Project into the array at header +&10: x' = &A0 x / z and
 *    y' = &80 y / z, with 1/z from recip_table (z/4 when |z| >= &4000).
 *
 * Then faces_add tests the faces.
 *
 * Conv: the original keeps the object pointer in a literal word at &13940
 * (self-modifying code), so that every register, r12 included, is free for
 * the matrix. It sets r12 again from the pc.
 *
 * Conv: the multiplies are MUL and MLA: their sums wrap at 32 bits.
 *
 * \return The next section: next_object, or object_remove for a far
 * power-up.
 */
static section_t object_draw(magstate_t *state)
{
  u32 r8_obj;     /* the object (was r8, then the literal at &13940) */
  s32 dist2_e;    /* dist2's exponent (was r1) */
  u32 r0_type;    /* (was r0) */
  s32 mat[9];     /* a matrix as integers x 2^15 (was r0-r7, r12) */
  int i;          /* loop counter */
  u32 sp_in;      /* input vertex (was sp) */
  u32 lr_out;     /* output vertex (was lr) */
  s32 r8;         /* x (was r8) */
  s32 r9;         /* y (was r9) */
  s32 r10;        /* z (was r10) */
  s32 rel[3];     /* rel_pos as integers (was r0-r2) */
  s32 r5_view_y;  /* (was r5) */
  s32 r6_view_z;  /* (was r6) */
  u32 r11_shift;  /* 2 for a far z, else 0 (was r11) */
  s32 r10_index;  /* recip_table index (was r10) */
  u32 r5_word;    /* recip_table entry (was r5) */
  s32 r6_e;       /* its exponent (was r6) */
  s32 r5_m;       /* its mantissa (was r5) */

  r8_obj  = state->object;
  dist2_e = (s32) ldr_ws(dist2 + 4);
  r0_type = ldrb(state, r8_obj + obj_TYPE);
  if (dist2_e <= -0xF)
  {
    if (r0_type < 0xA || r0_type > 0xE)
      return section_NEXT_OBJECT;
    return section_OBJECT_REMOVE;
  }
  if (r0_type == 0x30 && ldr_ws(game_state) != 1)
    return section_NEXT_OBJECT;

  if (r0_type != 4)
  {
    for (i = 0; i < 9; i++)
      mat[i] = fix15(state, r8_obj + obj_MATRIX + (u32) i * 8);
    sp_in  = r8_obj + 0xD4;
    lr_out = r8_obj + ldr(state, r8_obj + 8);
    for (;;)
    {
      r8 = (s32) ldr(state, sp_in);
      if ((u32) r8 == END_MARKER)
        break;
      r9     = (s32) ldr(state, sp_in + 4);
      r10    = (s32) ldr(state, sp_in + 8);
      sp_in += 12;
      for (i = 0; i < 3; i++)
      {
        str(state,
            lr_out,
            (u32) asr_reg((s32) ((u32) r8 * (u32) mat[i] +
                                 (u32) r9 * (u32) mat[3 + i] +
                                 (u32) r10 * (u32) mat[6 + i]),
                          15));
        lr_out += 4;
      }
    }
  }

  /* World to ship-relative. */
  for (i = 0; i < 3; i++)
    rel[i] = asr_reg((s32) ldr_ws(rel_pos + (u32) i * 8),
                     ldr_ws(rel_pos + (u32) i * 8 + 4));
  lr_out = r8_obj + ldr(state, r8_obj + 8);
  sp_in  = r8_obj + ldr(state, r8_obj + 0xC);
  for (;;)
  {
    r8 = (s32) ldr(state, lr_out);
    if ((u32) r8 == END_MARKER)
      break;
    for (i = 0; i < 3; i++)
      str(state,
          sp_in + (u32) i * 4,
          ldr(state, lr_out + (u32) i * 4) + (u32) rel[i]);
    lr_out += 12;
    sp_in  += 12;
  }

  /* Rotate by the camera matrix, in place. */
  for (i = 0; i < 9; i++)
    mat[i] = (s32) ldr_ws(camera + (u32) i * 4);
  for (sp_in = r8_obj + ldr(state, r8_obj + 0xC); ; sp_in += 12)
  {
    r8 = (s32) ldr(state, sp_in);
    if ((u32) r8 == END_MARKER)
      break;
    r9  = (s32) ldr(state, sp_in + 4);
    r10 = (s32) ldr(state, sp_in + 8);
    for (i = 0; i < 3; i++)
      str(state,
          sp_in + (u32) i * 4,
          (u32) asr_reg((s32) ((u32) r8 * (u32) mat[i * 3] +
                               (u32) r9 * (u32) mat[i * 3 + 1] +
                               (u32) r10 * (u32) mat[i * 3 + 2]),
                        15));
  }

  /* Add the view offsets. */
  r5_view_y = (s32) ldr_ws(view_y);
  r6_view_z = (s32) ldr_ws(view_z);
  for (sp_in = r8_obj + ldr(state, r8_obj + 0xC); ; sp_in += 12)
  {
    if (ldr(state, sp_in) == END_MARKER)
      break;
    str(state, sp_in + 4, ldr(state, sp_in + 4) + (u32) r5_view_y);
    str(state, sp_in + 8, ldr(state, sp_in + 8) + (u32) r6_view_z);
  }

  /* Project. */
  sp_in  = r8_obj + ldr(state, r8_obj + 0xC);
  lr_out = r8_obj + ldr(state, r8_obj + 0x10);
  for (;;)
  {
    r8 = (s32) ldr(state, sp_in);
    if ((u32) r8 == END_MARKER)
      break;
    r9     = (s32) ldr(state, sp_in + 4);
    r10    = (s32) ldr(state, sp_in + 8);
    sp_in += 12;

    r8        = (s32) (0xA0u * (u32) r8);
    r9        = (s32) (0x80u * (u32) r9);
    r11_shift = (r10 >= 0x4000 || r10 <= -0x4000) ? 2 : 0;
    r10_index = asr_reg(r10, r11_shift);
    r5_word   = ldr(state,
                    WS + ws_recip_table +
                    (u32) (r10_index < 0 ? -r10_index : r10_index) * 4);
    r6_e      = (s32) (r5_word >> 24);
    r5_m      = asr_reg((s32) (r5_word << 15), 15);
    if (r10_index < 0)
      r5_m = negm(r5_m);
    r5_m  = asr_reg(r5_m, r11_shift + 8);
    r6_e -= 8;
    str(state, lr_out, (u32) asr_reg((s32) ((u32) r5_m * (u32) r8), (u32) r6_e));
    str(state, lr_out + 4,
        (u32) asr_reg((s32) ((u32) r5_m * (u32) r9), (u32) r6_e));
    str(state, lr_out + 8, (u32) r10);
    lr_out += 12;
  }

  faces_add(state, r8_obj);

  return section_NEXT_OBJECT;
}

/**
 * $13B90: Next object
 *
 * The listing warns that r12 may not be the workspace on the paths from
 * &1161C, &11B04, &13808, &13810 and &1382C. It is the workspace on all of
 * them: only the draw code (&13830 to &13B84) uses r12 for other values,
 * and it sets r12 again from the pc before it falls through to here.
 *
 * \return The next section: move_objects.
 */
static section_t next_object(magstate_t *state)
{
  str_ws(move_index, ldr_ws(move_index) + 1);
  return section_MOVE_OBJECTS;
}

/**
 * Rotate a list of points by the camera matrix: each x, y and z times the
 * rows, scaled back by 2^15.
 *
 * \param[in] state The game.
 * \param[in] in    The points, ending with END_MARKER. (was lr or sp)
 * \param[in] in_step  Bytes from one input point to the next.
 * \param[in] out   Where the rotated points go. (was lr)
 * \param[in] out_step Bytes from one output point to the next.
 */
static void camera_rotate(magstate_t *state,
                          u32 in, u32 in_step, u32 out, u32 out_step)
{
  s32 cam[9]; /* the camera matrix (was r0-r7 and sp or r12) */
  int i;      /* loop counter */
  s32 r8;     /* x (was r8) */
  s32 r9;     /* y (was r9) */
  s32 r10;    /* z (was r10) */

  for (i = 0; i < 9; i++)
    cam[i] = (s32) ldr_ws(camera + (u32) i * 4);
  for (;; in += in_step, out += out_step)
  {
    r8 = (s32) ldr(state, in);
    if ((u32) r8 == END_MARKER)
      break;
    r9  = (s32) ldr(state, in + 4);
    r10 = (s32) ldr(state, in + 8);
    for (i = 0; i < 3; i++)
      str(state,
          out + (u32) i * 4,
          (u32) asr_reg((s32) ((u32) r8 * (u32) cam[i * 3] +
                               (u32) r9 * (u32) cam[i * 3 + 1] +
                               (u32) r10 * (u32) cam[i * 3 + 2]),
                        15));
  }
}

/**
 * $13BA0: The stars, unless the screen flashes (flash >= 4)
 *
 * Each star (16 bytes: x, y, z and its sprite number) is rotated by the
 * camera into star_view, with no translation: the stars are at infinity.
 * Each star with z >= &4800 is projected and its sprite is plotted, clipped
 * to the screen (x +/-&9F, y +/-&80). A sprite is rows of a start column, a
 * length and the pixel bytes; a length of 0 ends it.
 *
 * Conv: the original keeps the camera's last element in sp.
 */
static void draw_stars(magstate_t *state)
{
  u32 sp_star;   /* star_view entry (was sp) */
  u32 r10_centre; /* the screen's centre row (was r10) */
  s32 r0_x;      /* (was r0) */
  s32 r1_y;      /* (was r1) */
  s32 r2_z;      /* (was r2) */
  u32 r11_sprite; /* sprite number (was r11) */
  u32 r5_word;   /* recip_table entry (was r5) */
  s32 r6_e;      /* (was r6) */
  s32 r5_m;      /* (was r5) */
  u32 r8_addr;   /* screen address (was r8) */
  u32 r9_data;   /* sprite data (was r9) */
  u32 r2_start;  /* the row's start column (was r2) */
  s32 r3_len;    /* its length (was r3) */
  u32 r11_next;  /* the next row's address (was r11) */
  s32 r5_clip;   /* pixels clipped (was r5) */

  /* The rotation writes word 3 (the sprite) to star_view first. */
  for (sp_star = WS + ws_stars; ; sp_star += 16)
  {
    if (ldr(state, sp_star) == END_MARKER)
      break;
    str(state, sp_star + 0x640 + 0xC, ldr(state, sp_star + 0xC));
  }
  camera_rotate(state, WS + ws_stars, 16, WS + ws_star_view, 16);

  r10_centre = ldr_ws(screen) + 0xA000;
  for (sp_star = WS + ws_star_view; ; sp_star += 16)
  {
    r0_x = (s32) ldr(state, sp_star);
    if ((u32) r0_x == END_MARKER)
      break;
    r1_y       = (s32) ldr(state, sp_star + 4);
    r2_z       = (s32) ldr(state, sp_star + 8);
    r11_sprite = ldr(state, sp_star + 0xC);
    if (r2_z < 0x4800)
      continue;

    r0_x    = asr_reg((s32) (0xA0u * (u32) r0_x), 8);
    r1_y    = asr_reg((s32) (0x80u * (u32) r1_y), 8);
    r2_z    = asr_reg(r2_z, 6);
    r5_word = ldr(state, WS + ws_recip_table + (u32) r2_z * 4);
    r6_e    = (s32) (r5_word >> 24) - 0xA - 8;
    r5_m    = asr_reg((s32) (r5_word << 15), 15);
    r5_m    = asr_reg(r5_m, (u32) r6_e);
    r0_x    = asr_reg((s32) ((u32) r5_m * (u32) r0_x), 16);
    r1_y    = asr_reg((s32) ((u32) r5_m * (u32) r1_y), 16);

    /* The screen address: centre row - y x &140 + &9F + x. */
    r8_addr = r10_centre - (u32) r1_y * 0x140 + 0x9F + (u32) r0_x;
    r9_data = WS + ws_sprite_data +
              ldr(state, WS + ws_sprite_offsets + r11_sprite * 4);
    for (;;)
    {
      r2_start = ldrb(state, r9_data);
      r3_len   = (s32) ldrb(state, r9_data + 1);
      r9_data += 2;
      if (r3_len == 0)
        break;
      if (r1_y > 0x80)
        break;
      r11_next = r8_addr - 0x140;
      r5_clip  = 0;
      if (r1_y > -0x80)
      {
        r5_clip = r0_x + (s32) r2_start;
        if (r5_clip < -0x9F)
        {
          r5_clip = -r5_clip - 0x9F;
          if (r5_clip >= r3_len)
            goto skip_row;
          r8_addr += (u32) r5_clip;
          r9_data += (u32) r5_clip;
          r3_len  -= r5_clip;
        }
        r5_clip = r0_x + (s32) r2_start + r3_len - 0xA1;
        if (r5_clip < 0)
          r5_clip = 0;
        else if (r3_len - r5_clip <= 0)
          goto skip_row;
        else
          r3_len -= r5_clip;

        /* Copy the row's pixels, then the next row up. */
        r8_addr += r2_start;
        do
        {
          strb(state, r8_addr++, ldrb(state, r9_data++));
        }
        while (--r3_len != 0);
        r8_addr  = r11_next;
        r9_data += (u32) r5_clip;
        r1_y++;
        continue;
      }

skip_row:
      /* A row off the screen: skip its pixels. */
      r9_data += (u32) r3_len;
      r8_addr -= 0x140;
      r1_y++;
    }
  }
}

/**
 * $13D74: The dust
 *
 * Each point moves by -(ship velocity), then is rotated by the camera into
 * dust_view. A point behind (z <= -&1000) goes back ahead of the ship: + the
 * camera's third row / 4, with a random x; it is not plotted this frame.
 * Points with z >= &14 are plotted as one pixel: colour &D0, &D2 when nearer
 * (|z| <= &C00) and &FC when near (|z| <= &800).
 *
 * Conv: the original finds a point's dust entry from its dust_view entry
 * (- &258).
 */
static void draw_dust(magstate_t *state)
{
  u32 r8_ship;    /* object 0 (was r8) */
  s32 vel[3];     /* its velocity as integers (was r0-r2) */
  u32 sp_point;   /* dust entry (was sp) */
  int i;          /* loop counter */
  u32 r11_centre; /* the screen's centre row (was r11) */
  s32 r9_view_y;  /* (was r9) */
  s32 r10_view_z; /* (was r10) */
  s32 r0_x;       /* (was r0) */
  s32 r1_y;       /* (was r1) */
  s32 r2_z;       /* (was r2) */
  u32 r7_dust;    /* the dust entry (was r7) */
  int neg;        /* z was negative (was the N flag) */
  u32 r3_rng;     /* (was r3) */
  u32 r5_word;    /* recip_table entry (was r5) */
  s32 r6_e;       /* (was r6) */
  s32 r5_m;       /* (was r5) */
  u8  r0_colour;  /* (was r0) */

  r8_ship = ldr_ws(objects);
  for (i = 0; i < 3; i++)
    vel[i] = asr_reg((s32) ldr(state, r8_ship + obj_VELOCITY + (u32) i * 8),
                     ldr(state, r8_ship + obj_VELOCITY + (u32) i * 8 + 4));
  for (sp_point = WS + ws_dust; ; sp_point += 12)
  {
    if (ldr(state, sp_point) == END_MARKER)
      break;
    for (i = 0; i < 3; i++)
      str(state,
          sp_point + (u32) i * 4,
          ldr(state, sp_point + (u32) i * 4) - (u32) vel[i]);
  }
  camera_rotate(state, WS + ws_dust, 12, WS + ws_dust_view, 12);

  r11_centre = ldr_ws(screen) + 0xA000;
  r9_view_y  = (s32) ldr_ws(view_y);
  r10_view_z = (s32) ldr_ws(view_z);
  for (sp_point = WS + ws_dust_view; ; sp_point += 12)
  {
    r0_x = (s32) ldr(state, sp_point);
    if ((u32) r0_x == END_MARKER)
      break;
    r1_y = (s32) ldr(state, sp_point + 4);
    r2_z = (s32) ldr(state, sp_point + 8);

    if (r2_z <= -0x1000)
    {
      r7_dust = sp_point - 0x258;
      r3_rng  = ldr_ws(rng) >> 23;
      str(state,
          r7_dust,
          ldr(state, r7_dust) +
          (u32) asr_reg((s32) ldr_ws(camera + 0x18), 2) + r3_rng);
      str(state,
          r7_dust + 4,
          ldr(state, r7_dust + 4) +
          (u32) asr_reg((s32) ldr_ws(camera + 0x1C), 2));
      str(state,
          r7_dust + 8,
          ldr(state, r7_dust + 8) +
          (u32) asr_reg((s32) ldr_ws(camera + 0x20), 2));
      continue;
    }
    if (r2_z < 0x14)
      continue;

    r1_y += r9_view_y;
    r2_z += r10_view_z;
    r0_x  = (s32) (0xA0u * (u32) r0_x);
    r1_y  = (s32) (0x80u * (u32) r1_y);
    neg = r2_z < 0;
    if (neg)
      r2_z = -r2_z;
    r5_word = ldr(state, WS + ws_recip_table + (u32) r2_z * 4);
    r6_e    = (s32) (r5_word >> 24) - 8;
    r5_m    = asr_reg((s32) (r5_word << 15), 15);
    if (neg)
      r5_m = negm(r5_m);
    r5_m = asr_reg(r5_m, 8);
    r0_x = asr_reg((s32) ((u32) r5_m * (u32) r0_x), (u32) r6_e);
    r1_y = asr_reg((s32) ((u32) r5_m * (u32) r1_y), (u32) r6_e);
    if (r0_x >= 0xA0 || r0_x <= -0xA0 || r1_y >= 0x80 || r1_y <= -0x80)
      continue;

    r0_colour = 0xD0;
    if (r2_z <= 0xC00)
      r0_colour = 0xD2;
    if (r2_z <= 0x800)
      r0_colour = 0xFC;
    strb(state,
         r11_centre - (u32) r1_y * 0x140 + 0x9F + (u32) r0_x,
         r0_colour);
  }
}

/**
 * $13F48: Sort face_store by depth, farthest first (the painter's
 * algorithm)
 *
 * A Shell sort with gaps 7, 5, 3 and 1, each pass an insertion sort on the
 * 8-byte entries (depth, face), ascending by the signed depth. Entry 0 is
 * the END_MARKER, the least key, so it stays first; face_list points at the
 * last entry, n. The faces are drawn from face_list down.
 *
 * Quirk: the first step of each pass runs even when n is less than the
 * gap. It compares a stale entry past the list with entry 0 and puts it
 * back where it was.
 */
static void face_sort(magstate_t *state)
{
  static const u32 gaps[4] = { 7, 5, 3, 1 };
  u32 sp_store;  /* face_store (was sp) */
  s32 lr_n;      /* the last index (was lr) */
  int g;         /* pass number */
  u32 gap;       /* the gap */
  s32 r8_i;      /* the entry to insert (was r8) */
  s32 r0_key;    /* its depth (was r0) */
  u32 r1_face;   /* its face (was r1) */
  s32 r9_j;      /* the entry compared (was r9) */
  u32 r11_entry; /* its address (was r11) */
  s32 r2_key;    /* its depth (was r2) */
  u32 r3_face;   /* its face (was r3) */

  sp_store = WS + ws_face_store;
  lr_n     = (s32) ((ldr_ws(face_list) - sp_store) >> 3);
  for (g = 0; g < 4; g++)
  {
    gap  = gaps[g];
    r8_i = (s32) gap;
    do
    {
      r11_entry = sp_store + (u32) r8_i * 8;
      r0_key    = (s32) ldr(state, r11_entry);
      r1_face   = ldr(state, r11_entry + 4);
      r9_j      = r8_i - (s32) gap;
      do
      {
        r11_entry = sp_store + (u32) r9_j * 8;
        r2_key    = (s32) ldr(state, r11_entry);
        r3_face   = ldr(state, r11_entry + 4);
        if (r0_key >= r2_key)
          break;
        r11_entry = sp_store + (u32) (r9_j + (s32) gap) * 8;
        str(state, r11_entry, (u32) r2_key);
        str(state, r11_entry + 4, r3_face);
        r9_j -= (s32) gap;
      }
      while (r9_j >= 0);
      r11_entry = sp_store + (u32) (r9_j + (s32) gap) * 8;
      str(state, r11_entry, (u32) r0_key);
      str(state, r11_entry + 4, r1_face);
      r8_i++;
    }
    while (r8_i <= lr_n);
  }
}

/**
 * $17448: Plot a run-length picture, from the bottom row up
 *
 * Each row is a start column, a length and the pixel bytes; a length of 0
 * ends the picture.
 *
 * \param[in] state The game.
 * \param[in] r9    The screen address of the bottom row. (was r9)
 * \param[in] sp    The picture. (was sp)
 */
static void rle_plot(magstate_t *state, u32 r9, u32 sp)
{
  u32 r2_start; /* (was r2) */
  u32 r3_len;   /* (was r3) */
  u32 r1_addr;  /* (was r1) */

  for (;;)
  {
    r2_start = ldrb(state, sp++);
    r3_len   = ldrb(state, sp++);
    if (r3_len == 0)
      break;
    r1_addr = r9 + r2_start;
    do
    {
      strb(state, r1_addr++, ldrb(state, sp++));
    }
    while (--r3_len != 0);
    r9 -= 0x140;
  }
}

/**
 * $17478: Copy a rectangle without a mask, from the top row down
 *
 * The picture is its width in bytes, its height, then the data a word at a
 * time. Quirk: the last width % 4 bytes of each row are not copied.
 *
 * \param[in] state The game.
 * \param[in] r9    The screen address of the top left. (was r9)
 * \param[in] sp    The picture. (was sp)
 */
static void rect_copy(magstate_t *state, u32 r9, u32 sp)
{
  u32 r10_width;  /* (was r10) */
  u32 r11_height; /* (was r11) */
  u32 r4_left;    /* bytes left in the row (was r4) */

  r10_width  = ldr(state, sp);
  r11_height = ldr(state, sp + 4);
  sp        += 8;
  do
  {
    for (r4_left = r10_width; r4_left >= 4; r4_left -= 4)
    {
      str(state, r9, ldr(state, sp));
      r9 += 4;
      sp += 4;
    }
    r9 += 0x140 - r10_width;
  }
  while (--r11_height != 0);
}

/**
 * $174D8: Copy a rectangle with a mask, from the top row down
 *
 * As rect_copy, but the data is pairs of words (data, mask): the screen
 * word becomes (screen AND NOT mask) OR data.
 *
 * \param[in] state The game.
 * \param[in] r9    The screen address of the top left. (was r9)
 * \param[in] sp    The picture. (was sp)
 *
 * \return The screen address the height's rows down, which the level
 * message goes on from. (r9)
 */
static u32 rect_copy_masked(magstate_t *state, u32 r9, u32 sp)
{
  u32 r10_width;  /* (was r10) */
  u32 r11_height; /* (was r11) */
  u32 lr_left;    /* bytes left in the row (was lr) */

  r10_width  = ldr(state, sp);
  r11_height = ldr(state, sp + 4);
  sp        += 8;
  do
  {
    for (lr_left = r10_width; lr_left >= 4; lr_left -= 4)
    {
      str(state,
          r9,
          (ldr(state, r9) & ~ldr(state, sp + 4)) | ldr(state, sp));
      r9 += 4;
      sp += 8;
    }
    r9 += 0x140 - r10_width;
  }
  while (--r11_height != 0);
  return r9;
}

/**
 * $16A54: Draw a string with a mask
 *
 * ' ' moves on 8 pixels and &FF ends the string. Each other character is
 * ch - '0' into the font: 7 rows of (data0, mask0, data1, mask1), drawn as
 * in rect_copy_masked.
 *
 * \param[in] state The game.
 * \param[in] r9    The screen address of the top left. (was r9)
 * \param[in] sp    The string. (was sp)
 *
 * \return The screen address after the string, which the title pages go
 * on from. (r9)
 */
static u32 text_plot(magstate_t *state, u32 r9, u32 sp)
{
  u32 r0_ch;   /* (was r0) */
  u32 r10_src; /* the character's font data (was r10) */
  int row;     /* row counter */
  int word;    /* word counter */
  u32 addr;    /* the screen word */

  for (;;)
  {
    r0_ch = ldrb(state, sp++);
    if (r0_ch == 0x20)
    {
      r9 += 8;
      continue;
    }
    if (r0_ch == 0xFF)
      break;
    r10_src = WS + ws_font + (r0_ch - 0x30) * 0x70;
    for (row = 0; row < 7; row++)
    {
      for (word = 0; word < 2; word++)
      {
        addr = r9 + (u32) word * 4;
        str(state,
            addr,
            (ldr(state, addr) & ~ldr(state, r10_src + 4)) |
            ldr(state, r10_src));
        r10_src += 8;
      }
      r9 += 0x140;
    }
    r9 = r9 - 0x8C0 + 8;
  }
  return r9;
}

/**
 * $16B70: Draw a string's silhouette
 *
 * As text_plot, but each word only ORs in the mask: screen |= mask. The
 * options menu draws its chosen row so.
 *
 * \param[in] state The game.
 * \param[in] r9    The screen address of the top left. (was r9)
 * \param[in] sp    The string. (was sp)
 *
 * \return The screen address after the string. (r9)
 */
static u32 text_shadow(magstate_t *state, u32 r9, u32 sp)
{
  u32 r0_ch;   /* (was r0) */
  u32 r10_src; /* the character's font data (was r10) */
  int row;     /* row counter */
  int word;    /* word counter */
  u32 addr;    /* the screen word */

  for (;;)
  {
    r0_ch = ldrb(state, sp++);
    if (r0_ch == 0x20)
    {
      r9 += 8;
      continue;
    }
    if (r0_ch == 0xFF)
      break;
    r10_src = WS + ws_font + (r0_ch - 0x30) * 0x70;
    for (row = 0; row < 7; row++)
    {
      for (word = 0; word < 2; word++)
      {
        addr = r9 + (u32) word * 4;
        str(state, addr, ldr(state, addr) | ldr(state, r10_src + 4));
        r10_src += 8;
      }
      r9 += 0x140;
    }
    r9 = r9 - 0x8C0 + 8;
  }
  return r9;
}

/**
 * $14098: The title, in the attract mode
 *
 * Clears a stepped area of the screen, draws the three title pictures and
 * the three run-length pictures over it, then a badge and "DEMO VERSION"
 * under it.
 *
 * Conv: the original clears the area and draws the badge with unrolled
 * stores of registers holding 0, 1, 2 and 3. Here the same stores are
 * tables of rows. The badge's right edge is not always the mirror of its
 * left (row 120).
 */
static void draw_title(magstate_t *state)
{
  /* The cleared rows 36 to 50: the first column and the width. */
  static const u8 clear[15][2] =
  {
    { 152, 20 }, { 148, 28 }, { 144, 36 }, { 144, 40 }, { 140, 48 },
    { 140, 48 }, { 136, 52 }, { 132, 60 }, { 132, 60 }, { 132, 64 },
    { 132, 64 }, { 132, 64 }, { 128, 68 }, { 128, 72 }, { 128, 72 }
  };
  /* The badge rows 91 to 120: the left and right edge columns. */
  static const u8 badge[30][2] =
  {
    { 122, 206 }, { 122, 206 }, { 123, 205 }, { 123, 205 }, { 124, 204 },
    { 125, 203 }, { 125, 203 }, { 126, 202 }, { 126, 202 }, { 127, 201 },
    { 127, 201 }, { 128, 200 }, { 129, 199 }, { 130, 198 }, { 130, 198 },
    { 131, 197 }, { 132, 196 }, { 133, 195 }, { 134, 194 }, { 135, 193 },
    { 136, 192 }, { 137, 191 }, { 139, 189 }, { 140, 188 }, { 142, 186 },
    { 144, 184 }, { 145, 183 }, { 147, 181 }, { 150, 178 }, { 152, 174 }
  };
  u32 r9_screen; /* the screen (was r9) */
  u32 row;       /* row counter */
  u32 addr;      /* the row's address */
  u32 x;         /* column */
  u8  colour;    /* the badge edge colour */

  r9_screen = ldr_ws(screen);
  for (row = 0; row < 15; row++)
  {
    addr = r9_screen + (36 + row) * 0x140;
    for (x = 0; x < clear[row][1]; x++)
      strb(state, addr + clear[row][0] + x, 0);
  }

  rect_copy_masked(state, r9_screen + 0x3D60, WS + ws_title_logo);
  rect_copy(state, r9_screen + 0x4038, WS + ws_title_band);
  rect_copy_masked(state, r9_screen + 0x3E14, WS + ws_title_ship);
  rle_plot(state, r9_screen + 0x3F15, WS + ws_title_rle);
  rle_plot(state, r9_screen + 0x3EFE, WS + ws_title_rle + 0x132);
  rle_plot(state, r9_screen + 0x3F27, WS + ws_title_rle + 0x1F5);

  /* The badge: colour 3 at the edges, then 2, then 1; black inside. */
  for (row = 0; row < 30; row++)
  {
    colour = row < 11 ? 3 : row < 24 ? 2 : 1;
    addr   = r9_screen + (91 + row) * 0x140;
    strb(state, addr + badge[row][0], colour);
    for (x = badge[row][0] + 1u; x < badge[row][1]; x++)
      strb(state, addr + x, 0);
    strb(state, addr + badge[row][1], colour);
  }

  /* "DEMO VERSION": the full game has none. */
  if (!FULL)
    text_plot(state, r9_screen + 0x7230, WS + ws_demo_text);
}

/** The least of four values. */
static s32 min4(s32 a, s32 b, s32 c, s32 d)
{
  s32 m;

  m = a;
  if (b < m)
    m = b;
  if (c < m)
    m = c;
  if (d < m)
    m = d;
  return m;
}

/** The greatest of four values. */
static s32 max4(s32 a, s32 b, s32 c, s32 d)
{
  s32 m;

  m = a;
  if (b > m)
    m = b;
  if (c > m)
    m = c;
  if (d > m)
    m = d;
  return m;
}

/**
 * $147E4: The face's shade, from 0 (darkest) to 22 (lightest)
 *
 * Colour &17 is the exhaust: random bright shades (7 to 22) with the
 * object's thrust flag (+&1B) on, else shade 0. For other colours, flat
 * shading: the x component of the face normal (the cross product of two
 * edges, A - B and C - B, of the world vertices) times the face's light
 * factor and 12 gives a shade from -11 to +11.
 *
 * Conv: the original compares the colour times 3 with &45.
 *
 * \param[in] state  The game.
 * \param[in] r8_obj The object.
 * \param[in] r10_corners The face's corners, a byte each.
 * \param[in] r11_colour  The face's colour.
 * \param[in] r9_light    The face's light factor.
 *
 * \return The shade.
 */
static s32 face_shade(magstate_t *state,
                      u32 r8_obj, u32 r10_corners, u32 r11_colour,
                      s32 r9_light)
{
  u32 sp_world; /* the world vertices (was sp) */
  s32 a[3];     /* corner A (was r0-r2) */
  s32 b[3];     /* corner B (was r3-r5) */
  s32 c[3];     /* corner C (was r6, r7 and sp) */
  int i;        /* loop counter */
  s32 r6_nx;    /* the normal's x component (was r6) */
  s32 r9_shade; /* (was r9) */

  if (r11_colour * 3 == 0x45)
  {
    if (ldrb(state, r8_obj + 0x1B) == 0)
      return 0;
    return (s32) (ldr_ws(rng) >> 28) + 7;
  }

  sp_world = r8_obj + ldr(state, r8_obj + 8);
  for (i = 0; i < 3; i++)
  {
    a[i] = (s32) ldr(state,
                     sp_world + (r10_corners & 0xFF) * 12 + (u32) i * 4);
    b[i] = (s32) ldr(state,
                     sp_world + ((r10_corners >> 8) & 0xFF) * 12 +
                     (u32) i * 4);
    c[i] = (s32) ldr(state,
                     sp_world + ((r10_corners >> 16) & 0xFF) * 12 +
                     (u32) i * 4);
  }
  r6_nx    = (s32) ((u32) (a[1] - b[1]) * (u32) (c[2] - b[2]) -
                    (u32) (a[2] - b[2]) * (u32) (c[1] - b[1]));
  r6_nx    = (s32) ((u32) r9_light * (u32) r6_nx);
  r9_shade = asr_reg((s32) (12u * (u32) r6_nx), 24);
  if (r9_shade < -11)
    r9_shade = -11;
  if (r9_shade > 11)
    r9_shade = 11;
  return r9_shade + 11;
}

/**
 * Clip an edge's x to a row: x0 + (x0 - x1) (row - y0) / (y0 - y1), with
 * the reciprocal from recip_table.
 *
 * \param[in] state The game.
 * \param[in] xd    The x difference, towards the end that moves.
 * \param[in] d     The y difference, positive.
 * \param[in] k     The rows to move.
 *
 * \return The x offset from the end that stays.
 */
static s32 clip_x(magstate_t *state, s32 xd, s32 d, s32 k)
{
  s32 r5_m; /* (was r5) */
  s32 r6_e; /* (was r6) */

  funpack(ldr(state, WS + ws_recip_table + (u32) d * 4), &r5_m, &r6_e);
  r6_e -= 7;
  r5_m  = asr_reg(r5_m, 7);
  return asr_reg((s32) ((u32) r5_m * (u32) xd * (u32) k), (u32) r6_e);
}

/**
 * $14CE8: One edge of the polygon into the edge table
 *
 * Clips the edge to rows 0 to &FF: an end that is off the screen moves
 * along the edge. Then walks the edge with Bresenham and writes its x into
 * the table, one row at a time (8 bytes a row: two columns, the sides).
 * A steep edge has one x a row. A shallow edge has several: it keeps the
 * outer x, the first of the row when x and the row go opposite ways, else
 * the last. A flat edge writes nothing.
 *
 * From the second edge on, an edge whose row step has the other sign from
 * the edge before it (it turns back) moves the table to the other column.
 *
 * Conv: the original has four copies of this code, one for each edge; only
 * the first does not test for the turn.
 *
 * \param[in]     state The game.
 * \param[in]     r0_x0 (was r0)
 * \param[in]     r1_y0 (was r1)
 * \param[in]     r2_x1 (was r2)
 * \param[in]     r3_y1 (was r3)
 * \param[in,out] r9_table The edge table's column. (was r9)
 * \param[in,out] r7_step  The row step of the edge before, +1 or -1. It
 *                         is corner 3's y before the first edge. (was r7)
 * \param[in]     turn  Test for the turn.
 */
static void poly_edge(magstate_t *state,
                      s32 r0_x0, s32 r1_y0, s32 r2_x1, s32 r3_y1,
                      u32 *r9_table, s32 *r7_step, int turn)
{
  s32 r10_end; /* the last row (was r10) */
  s32 r11_row; /* (was r11) */
  s32 sp_x;    /* (was sp) */
  s32 r5_dy;   /* (was r5) */
  s32 r4_dx;   /* (was r4) */
  s32 r6_xs;   /* the x step (was r6) */
  s32 r3_err;  /* the error term (was r3) */
  s32 r1_adj;  /* (was r1) */

  /* Clip to row 0. */
  if (r1_y0 >= 0)
  {
    if (r3_y1 < 0)
    {
      r2_x1 = clip_x(state, r0_x0 - r2_x1, r1_y0 - r3_y1, -r1_y0) + r0_x0;
      r3_y1 = 0;
    }
  }
  else
  {
    if (r3_y1 < 0)
      return;
    r0_x0 = clip_x(state, r2_x1 - r0_x0, r3_y1 - r1_y0, -r1_y0) + r0_x0;
    r1_y0 = 0;
  }

  /* Clip to row &FF. */
  if (r1_y0 < 0x100)
  {
    if (r3_y1 >= 0x100)
    {
      r2_x1 = clip_x(state, r2_x1 - r0_x0, r3_y1 - r1_y0, 0xFF - r1_y0) +
              r0_x0;
      r3_y1 = 0xFF;
    }
  }
  else
  {
    if (r3_y1 >= 0x100)
      return;
    r0_x0 = clip_x(state, r0_x0 - r2_x1, r1_y0 - r3_y1, 0xFF - r1_y0) +
            r0_x0;
    r1_y0 = 0xFF;
  }

  /* Bresenham. */
  r10_end = r3_y1;
  r11_row = r1_y0;
  sp_x    = r0_x0;
  r5_dy   = r3_y1 - r1_y0;
  if (r5_dy == 0)
    return;
  if (turn && (r5_dy ^ *r7_step) < 0)
    *r9_table += 4;
  if (r5_dy < 0)
  {
    *r7_step = -1;
    r5_dy    = -r5_dy;
  }
  else
  {
    *r7_step = 1;
  }
  r4_dx = r2_x1 - r0_x0;
  r6_xs = 1;
  if (r4_dx < 0)
  {
    r6_xs = -1;
    r4_dx = -r4_dx;
  }

  if (r4_dx == 0)
  {
    /* Vertical. */
    do
    {
      str(state, *r9_table + (u32) r11_row * 8, (u32) sp_x);
      r11_row += *r7_step;
    }
    while (r11_row != r10_end);
  }
  else if (r4_dx < r5_dy)
  {
    /* Steep: one x a row. */
    r3_err = 2 * r4_dx - r5_dy;
    r1_adj = r3_err - r5_dy;
    do
    {
      str(state, *r9_table + (u32) r11_row * 8, (u32) sp_x);
      r11_row += *r7_step;
      if (r3_err < 0)
      {
        r3_err += 2 * r4_dx;
      }
      else
      {
        sp_x   += r6_xs;
        r3_err += r1_adj;
      }
    }
    while (r11_row != r10_end);
  }
  else
  {
    /* Shallow: several x a row; keep the outer one. */
    r3_err = 2 * r5_dy - r4_dx;
    r1_adj = r3_err - r4_dx;
    if ((r6_xs ^ *r7_step) < 0)
    {
      do
      {
        str(state, *r9_table + (u32) r11_row * 8, (u32) sp_x);
        for (;;)
        {
          sp_x += r6_xs;
          if (r3_err >= 0)
            break;
          r3_err += 2 * r5_dy;
        }
        r11_row += *r7_step;
        r3_err  += r1_adj;
      }
      while (r11_row != r10_end);
    }
    else
    {
      do
      {
        for (;;)
        {
          sp_x += r6_xs;
          if (r3_err >= 0)
            break;
          r3_err += 2 * r5_dy;
        }
        str(state, *r9_table + (u32) r11_row * 8, (u32) (sp_x - r6_xs));
        r11_row += *r7_step;
        r3_err  += r1_adj;
      }
      while (r11_row != r10_end);
      sp_x = r2_x1;
    }
  }
  str(state, *r9_table + (u32) r11_row * 8, (u32) sp_x);
}

/**
 * $1551C: Fill the polygon's spans, from its top row to its bottom row
 *
 * Each row of the edge table holds its two sides. A row with the sides the
 * wrong way round, or off the screen, is skipped; the rest are clipped to
 * x 0 to &13F. A span is written a word at a time, with masks for a
 * partial first and last word; a span of 3 pixels or fewer from an
 * unaligned start is written in bytes. The colour's two pixels change
 * places on each row (a dither). Row y is screen row &FF - y.
 *
 * \param[in] state    The game.
 * \param[in] r9_table The edge table's last column. (was r9)
 */
static void poly_fill(magstate_t *state, u32 r9_table)
{
  s32 r10_bottom; /* (was r10) */
  s32 r1_top;     /* (was r1) */
  u32 r10_last;   /* the bottom row's entry (was r10) */
  u32 r9_entry;   /* the row's entry (was r9) */
  u32 r0_row;     /* the screen row (was r0) */
  u32 r4_colour;  /* (was r4-r7) */
  s32 sp_right;   /* (was sp) */
  s32 lr_left;    /* (was lr) */
  s32 r3_count;   /* the span's length - 1 (was r3) */
  u32 r1_addr;    /* (was r1) */
  u32 r11_skew;   /* the start's byte in its word (was r11) */
  u32 lr_mask;    /* (was lr) */
  u32 r11_word;   /* (was r11) */
  u32 shift;      /* the mask's shift */

  r9_table  -= 4;
  r10_bottom = (s32) ldr_ws(poly_bottom);
  if (r10_bottom > 0xFF)
    r10_bottom = 0xFF;
  r1_top = (s32) ldr_ws(scratch + 4);
  if (r1_top < 0)
    r1_top = 0;
  r10_last  = r9_table + (u32) r10_bottom * 8;
  r9_entry  = r9_table + (u32) r1_top * 8;
  r1_top    = 0xFF - r1_top;
  r4_colour = ldr_ws(face_colour);
  if (r1_top & 1)
    r4_colour = ror(r4_colour, 8);
  r0_row = ldr_ws(screen) + (u32) r1_top * 0x140;

  do
  {
    sp_right  = (s32) ldr(state, r9_entry);
    lr_left   = (s32) ldr(state, r9_entry + 4);
    r9_entry += 8;
    if (sp_right >= lr_left && lr_left < 0x140 && sp_right >= 0)
    {
      if (lr_left < 0)
        lr_left = 0;
      if (sp_right >= 0x140)
        sp_right = 0x13F;
      r3_count = sp_right - lr_left;
      r1_addr  = r0_row + (u32) lr_left;
      r11_skew = r1_addr & 3;
      if (r11_skew != 0 && r3_count <= 2)
      {
        /* A short span: bytes. */
        lr_mask = (r1_addr & 1) ? ror(r4_colour, 8) : r4_colour;
        do
        {
          strb(state, r1_addr++, (u8) lr_mask);
          lr_mask = ror(lr_mask, 8);
        }
        while (--r3_count >= 0);
      }
      else
      {
        if (r11_skew != 0)
        {
          /* An unaligned start: merge the first word with a mask. */
          r3_count = r3_count - 4 + (s32) r11_skew;
          lr_mask  = 0xFFFFFFFFu << (r11_skew * 8);
          r1_addr &= ~3u;
          r11_word = ldr(state, r1_addr);
          str(state,
              r1_addr,
              (r11_word & ~lr_mask) + (r4_colour & lr_mask));
          r1_addr += 4;
        }
        /* Whole words. */
        while (r3_count >= 4)
        {
          str(state, r1_addr, r4_colour);
          r1_addr  += 4;
          r3_count -= 4;
        }
        /* The last partial word, merged with a mask. */
        shift    = (u32) (r3_count + 1) * 8;
        lr_mask  = shift >= 32 ? 0 : 0xFFFFFFFFu << shift;
        r11_word = ldr(state, r1_addr);
        str(state,
            r1_addr,
            (r11_word & lr_mask) + (r4_colour & ~lr_mask));
      }
    }
    r0_row   -= 0x140;
    r4_colour = ror(r4_colour, 8);
  }
  while ((s32) r9_entry <= (s32) r10_last);
}

/**
 * $14A14: Draw one clipped polygon of a face
 *
 * Skips a polygon that faces away (the area sum of its trapezia is
 * negative). With specials left, no target and the special key held, a
 * polygon whose screen box holds (target_x, target_y) makes its object the
 * target, unless it is debris (&2x) or a ship (&3x). Then, with the origin
 * at the top left (+&A0, +&80), skips a polygon off the screen, turns the
 * corners so that the one with the least y is first, builds the edge
 * table and fills it.
 *
 * \param[in] state The game.
 * \param[in] p     The corners' x and y. (was r0-r7)
 */
static void draw_poly(magstate_t *state, s32 p[8])
{
  s32 r10_area;   /* (was r10) */
  int i;          /* loop counter */
  s32 r10_target; /* target_x or target_y (was r10) */
  s32 r8_min;     /* (was r8) */
  s32 r8_max;     /* (was r8) */
  u32 r9_index;   /* the face's object index (was r9) */
  u32 r8_obj;     /* (was r8) */
  u32 r10_class;  /* (was r10) */
  int r10_top;    /* the corner with the least y (was r10) */
  s32 r11_y;      /* (was r11) */
  s32 r11_x;      /* the greatest x (was r11) */
  s32 sp_x;       /* the least x (was sp) */
  s32 q[8];       /* the corners turned */
  u32 r9_table;   /* the edge table (was r9) */
  s32 r10_bottom; /* (was r10) */
  s32 r7_step;    /* (was r7) */

  r10_area = 0;
  for (i = 0; i < 4; i++)
    r10_area = (s32) ((u32) r10_area +
                      (u32) (p[i * 2] - p[(i * 2 + 2) & 7]) *
                      (u32) (p[i * 2 + 1] + p[(i * 2 + 3) & 7]));
  if (r10_area < 0)
    return;

  /* Lock on. */
  if ((s32) ldr_ws(specials) > 0 && ldr_ws(target) == 0 &&
      inkey(state, ldr_ws(special_key)))
  {
    for (i = 0; i < 2; i++)
    {
      r10_target = (s32) ldr_ws(target_x + (u32) i * 4);
      r8_min     = min4(p[i], p[i + 2], p[i + 4], p[i + 6]);
      r8_max     = max4(p[i], p[i + 2], p[i + 4], p[i + 6]);
      if (r10_target < r8_min || r10_target > r8_max)
        break;
    }
    if (i == 2)
    {
      /* face_list has moved down: the face is the next entry. */
      r9_index  = ldr(state, ldr_ws(face_list) + 0xC) & 0xFF;
      r8_obj    = ldr(state, WS + ws_objects + r9_index * 4);
      r10_class = ldrb(state, r8_obj + obj_TYPE) >> 4;
      if (r10_class != 2 && r10_class != 3)
        str_ws(target, r9_index);
    }
  }

  /* Fill. */
  for (i = 0; i < 4; i++)
  {
    p[i * 2]     += 0xA0;
    p[i * 2 + 1] += 0x80;
  }
  r10_top = 0;
  r11_y   = p[1];
  for (i = 1; i < 4; i++)
    if (p[i * 2 + 1] < r11_y)
    {
      r11_y   = p[i * 2 + 1];
      r10_top = i;
    }
  if (r11_y > 0xFF)
    return;
  r11_x = max4(p[0], p[2], p[4], p[6]);
  if (r11_x < 0)
    return;
  sp_x = min4(p[0], p[2], p[4], p[6]);
  if (sp_x >= 0x140)
    return;
  for (i = 0; i < 8; i++)
    q[i] = p[(i + r10_top * 2) & 7];

  for (i = 0; i < 8; i++)
    str_ws(scratch + (u32) i * 4, (u32) q[i]);
  r9_table   = WS + ws_dsym_stack;
  r10_bottom = max4(q[3], q[5], q[7], q[7]);
  if (r10_bottom <= 0)
    return;
  str_ws(poly_bottom, (u32) r10_bottom);
  if (q[1] == r10_bottom)
  {
    /* A flat face: one span. */
    str(state, r9_table + (u32) q[1] * 8, (u32) r11_x);
    r9_table += 4;
    str(state, r9_table + (u32) q[1] * 8, (u32) sp_x);
  }
  else
  {
    r7_step = q[7];
    poly_edge(state, q[0], q[1], q[2], q[3], &r9_table, &r7_step, 0);
    poly_edge(state, q[2], q[3], q[4], q[5], &r9_table, &r7_step, 1);
    poly_edge(state, q[4], q[5], q[6], q[7], &r9_table, &r7_step, 1);
    poly_edge(state, q[6], q[7], q[0], q[1], &r9_table, &r7_step, 1);
  }
  poly_fill(state, r9_table);
}

/**
 * $14894: Clip a face to the near plane z = &32
 *
 * Sutherland-Hodgman, one edge at a time: keeps the corners in front;
 * where an edge crosses, adds the crossing, projected at z = &32. The
 * result, up to five corners, goes to clip_poly. A repeated corner (a
 * triangle) ends the face.
 *
 * \param[in] state  The game.
 * \param[in] r8_obj The object.
 * \param[in] r10_corners The face's corners, a byte each.
 */
static void near_clip(magstate_t *state, u32 r8_obj, u32 r10_corners)
{
  u32 sp_proj;   /* the projected vertices (was sp) */
  u32 lr_view;   /* the view vertices (was lr) */
  u32 r8_out;    /* (was r8) */
  int i;         /* loop counter */
  u32 r9_index;  /* the corner's offset / 4 (was r9) */
  s32 r0_x;      /* the corner before: view x (was r0) */
  s32 r1_y;      /* view y (was r1) */
  s32 r2_z;      /* view z (was r2) */
  u32 r11_n;     /* corner counter (was r11) */
  u32 r6_prev;   /* (was r6) */
  s32 r3_px;     /* the corner: projected x (was r3) */
  s32 r4_py;     /* projected y (was r4) */
  s32 r5_z;      /* z (was r5) */
  s32 r7_dz;     /* (was r7) */
  int neg;       /* dz was negative (was the N flag) */
  s32 r6_t;      /* (was r6) */
  s32 r3_vx;     /* the corner: view x (was r3) */
  s32 r4_vy;     /* view y (was r4) */
  s32 r2_cy;     /* the crossing's y (was r2) */
  s32 r1_m;      /* (was r1) */
  s32 r3_e;      /* (was r3) */

  sp_proj = r8_obj + ldr(state, r8_obj + 0x10);
  lr_view = r8_obj + ldr(state, r8_obj + 0xC);
  for (i = 0; i < 10; i++)
    str_ws(clip_poly + (u32) i * 4, END_MARKER);

  r8_out   = WS + ws_clip_poly;
  r9_index = (r10_corners >> 24) * 3;
  r0_x     = (s32) ldr(state, lr_view + r9_index * 4);
  r1_y     = (s32) ldr(state, lr_view + r9_index * 4 + 4);
  r2_z     = (s32) ldr(state, lr_view + r9_index * 4 + 8);
  for (r11_n = 0; r11_n != 4; r11_n++)
  {
    r6_prev  = r9_index;
    r9_index = ((r10_corners >> (r11_n * 8)) & 0xFF) * 3;
    if (r9_index == r6_prev)
      break;
    r3_px = (s32) ldr(state, sp_proj + r9_index * 4);
    r4_py = (s32) ldr(state, sp_proj + r9_index * 4 + 4);
    r5_z  = (s32) ldr(state, sp_proj + r9_index * 4 + 8);

    /* Does the edge cross z = &32? */
    r7_dz = r5_z - r2_z;
    if (((r2_z - 0x32) ^ (r5_z - 0x32)) < 0 && r7_dz != 0)
    {
      r3_vx = (s32) ldr(state, lr_view + r9_index * 4);
      r4_vy = (s32) ldr(state, lr_view + r9_index * 4 + 4);

      /* t = (&32 - z1) / (z2 - z1), then x and y along the edge. */
      neg = r7_dz < 0;
      if (neg)
        r7_dz = -r7_dz;
      funpack(ldr(state, WS + ws_recip_table + (u32) r7_dz * 4),
              &r6_t, &r7_dz);
      if (neg)
        r6_t = -r6_t;
      r6_t   = asr_reg(r6_t, 4);
      r7_dz -= 4;
      r6_t   = (s32) ((u32) (0x32 - r2_z) * (u32) r6_t);
      r3_vx  = asr_reg((s32) ((u32) (r3_vx - r0_x) * (u32) r6_t),
                       (u32) r7_dz) + r0_x;
      r2_cy  = asr_reg((s32) ((u32) (r4_vy - r1_y) * (u32) r6_t),
                       (u32) r7_dz) + r1_y;

      /* Project the crossing at z = &32. */
      funpack(ldr(state, WS + ws_recip_table + 0x32 * 4), &r1_m, &r3_e);
      r1_m  = asr_reg(r1_m, 8);
      r3_e -= 8;
      str(state,
          r8_out,
          (u32) asr_reg((s32) ((u32) r1_m * (0xA0u * (u32) r3_vx)),
                        (u32) r3_e));
      str(state,
          r8_out + 4,
          (u32) asr_reg((s32) ((u32) r1_m * (0x80u * (u32) r2_cy)),
                        (u32) r3_e));
      r8_out += 8;
    }

    /* Keep the corner if it is in front. */
    r0_x = (s32) ldr(state, lr_view + r9_index * 4);
    r1_y = (s32) ldr(state, lr_view + r9_index * 4 + 4);
    r2_z = (s32) ldr(state, lr_view + r9_index * 4 + 8);
    if (r5_z >= 0x32)
    {
      str(state, r8_out, (u32) r3_px);
      str(state, r8_out + 4, (u32) r4_py);
      r8_out += 8;
    }
  }
}

/**
 * $14784: Draw the sorted faces, nearest last
 *
 * For each face from face_list down to the END_MARKER: its shade gives
 * face_colour (a shade is a halfword of two pixels, repeated in the word);
 * it is clipped to the near plane, and its polygon drawn. A clipped face
 * with five corners also draws (4, 0, 3) as a second polygon, with its last
 * corner doubled.
 *
 * Conv: the original loads the shade's halfword with a word load at a
 * halfword address, which the ARM rotates; here two byte loads.
 */
static void draw_faces(magstate_t *state)
{
  u32 r0_list;    /* (was r0) */
  u32 r11_face;   /* the face and object index (was r11) */
  u32 r8_obj;     /* (was r8) */
  u32 lr_face;    /* (was lr) */
  u32 r10_corners; /* (was r10) */
  u32 r11_colour; /* (was r11) */
  s32 r9_shade;   /* (was r9) */
  u32 lr_shade;   /* the halfword (was lr) */
  u32 r0_colour;  /* (was r0) */
  s32 p[8];       /* the polygon (was r0-r7) */
  int i;          /* loop counter */

  for (;;)
  {
    r0_list = ldr_ws(face_list);
    if (ldr(state, r0_list) == END_MARKER)
      break;
    r11_face = ldr(state, r0_list + 4);
    str_ws(face_list, r0_list - 8);

    r8_obj      = ldr(state, WS + ws_objects + (r11_face & 0xFFFF) * 4);
    lr_face     = r8_obj + ldr(state, r8_obj + 0x14) + (r11_face >> 16) * 12;
    r10_corners = ldr(state, lr_face);
    r11_colour  = ldr(state, lr_face + 4) & 0xFF;
    r9_shade    = face_shade(state, r8_obj, r10_corners, r11_colour,
                             (s32) ldr(state, lr_face + 8));
    lr_shade    = WS + ws_shades + r11_colour * 48 + (u32) r9_shade * 2;
    r0_colour   = (u32) ldrb(state, lr_shade) |
                  (u32) ldrb(state, lr_shade + 1) << 8;
    str_ws(face_colour, r0_colour << 16 | r0_colour);

    near_clip(state, r8_obj, r10_corners);

    if (ldr_ws(clip_poly) != END_MARKER)
    {
      for (i = 0; i < 8; i++)
        p[i] = (s32) ldr_ws(clip_poly + (u32) i * 4);
      if ((u32) p[6] == END_MARKER)
      {
        p[6] = p[4];
        p[7] = p[5];
      }
      draw_poly(state, p);
    }
    if (ldr_ws(clip_poly + 0x20) != END_MARKER)
    {
      p[0] = (s32) ldr_ws(clip_poly + 0x20);
      str_ws(clip_poly + 0x20, END_MARKER);
      p[1] = (s32) ldr_ws(clip_poly + 0x24);
      p[2] = (s32) ldr_ws(clip_poly);
      p[3] = (s32) ldr_ws(clip_poly + 4);
      p[4] = (s32) ldr_ws(clip_poly + 0x18);
      p[5] = (s32) ldr_ws(clip_poly + 0x1C);
      p[6] = p[4];
      p[7] = p[5];
      draw_poly(state, p);
    }
  }
}

/* ----- The HUD ----------------------------------------------------------- */

/**
 * $16C54: Copy a 12 x 12 pixel block, 12 bytes a row, to the screen.
 *
 * \param[in] state The game.
 * \param[in] r9    The screen address. (was r9)
 * \param[in] sp    The block. (was sp)
 */
static void block12_copy(magstate_t *state, u32 r9, u32 sp)
{
  int row;  /* row counter */
  int word; /* word counter */

  for (row = 0; row < 12; row++)
  {
    for (word = 0; word < 3; word++)
    {
      str(state, r9 + (u32) word * 4, ldr(state, sp));
      sp += 4;
    }
    r9 += 0x140;
  }
}

/**
 * $16CD4: Draw a 12 x 12 sprite of the masked format without its mask: of
 * each 24-byte row (data, mask) x 3, only the data words.
 *
 * \param[in] state The game.
 * \param[in] r9    The screen address. (was r9)
 * \param[in] sp    The sprite. (was sp)
 */
static void sprite12_nomask(magstate_t *state, u32 r9, u32 sp)
{
  int row;  /* row counter */
  int word; /* word counter */

  for (row = 0; row < 12; row++)
  {
    for (word = 0; word < 3; word++)
    {
      str(state, r9 + (u32) word * 4, ldr(state, sp));
      sp += 8;
    }
    r9 += 0x140;
  }
}

/**
 * $16D6C: Draw a 12 x 12 sprite with its mask. Each 24-byte row is
 * (data, mask) x 3: screen := (screen BIC mask) ORR data.
 *
 * \param[in] state The game.
 * \param[in] r9    The screen address. (was r9)
 * \param[in] sp    The sprite. (was sp)
 */
static void sprite12_masked(magstate_t *state, u32 r9, u32 sp)
{
  int row;  /* row counter */
  int word; /* word counter */
  u32 addr; /* the screen word */

  for (row = 0; row < 12; row++)
  {
    for (word = 0; word < 3; word++)
    {
      addr = r9 + (u32) word * 4;
      str(state,
          addr,
          (ldr(state, addr) & ~ldr(state, sp + 4)) | ldr(state, sp));
      sp += 8;
    }
    r9 += 0x140;
  }
}

/**
 * $16F58: Clear a rectangle 12 rows high and r8 bytes wide (a whole number
 * of words; none if r8 < 4).
 *
 * Conv: the original clears 20, then 16, 12, 8 and 4 bytes at a time.
 *
 * \param[in] state The game.
 * \param[in] r9    The screen address. (was r9)
 * \param[in] r8    The width in bytes. (was r8)
 */
static void clear_rect12(magstate_t *state, u32 r9, s32 r8)
{
  int row; /* row counter */

  for (; r8 >= 4; r8 -= 4)
  {
    for (row = 0; row < 12; row++)
      str(state, r9 + (u32) row * 0x140, 0);
    r9 += 4;
  }
}

/** Clear n words of the screen from addr up. */
static void clear_words(magstate_t *state, u32 addr, int n)
{
  while (n-- > 0)
  {
    str(state, addr, 0);
    addr += 4;
  }
}

/** One span of the sight, its brackets or the frame round the view. */
typedef struct sight_span
{
  u8 row;    /* the screen row */
  u8 col;    /* the first column */
  u8 len;    /* its length in pixels */
  u8 colour;
}
sight_span_t;

/**
 * $156B8: The sight, its brackets and the frame round the view
 *
 * Conv: the original writes these with STR, STM and STRB at fixed offsets;
 * here they are a table of spans, in the original's order.
 */
static const sight_span_t sight_spans[] =
{
  /* The sight: a cross of colour &42 at (160, 52). The word store left of
   * the centre also writes a black pixel at column 156. */
  { 52, 160, 4, 0x42 }, { 52, 156, 1, 0x00 }, { 52, 157, 3, 0x42 },
  { 53, 160, 1, 0x42 }, { 54, 160, 1, 0x42 }, { 55, 160, 1, 0x42 },
  { 51, 160, 1, 0x42 }, { 50, 160, 1, 0x42 }, { 49, 160, 1, 0x42 },

  /* The brackets below it: colour &42 with an inner line of &23. */
  { 84, 104, 16, 0x42 }, { 84, 200, 16, 0x42 },
  { 84, 152, 8, 0x42 }, { 84, 160, 8, 0x42 },
  { 83, 104, 1, 0x42 }, { 83, 215, 1, 0x42 },
  { 83, 159, 1, 0x42 }, { 83, 160, 1, 0x23 },
  { 82, 104, 1, 0x42 }, { 82, 215, 1, 0x42 },
  { 82, 105, 1, 0x23 }, { 82, 214, 1, 0x23 },
  { 82, 159, 1, 0x42 }, { 82, 160, 1, 0x23 },
  { 81, 105, 1, 0x42 }, { 81, 214, 1, 0x42 },
  { 81, 104, 1, 0x23 }, { 81, 215, 1, 0x23 },
  { 81, 159, 1, 0x42 }, { 81, 160, 1, 0x23 },
  { 80, 105, 1, 0x42 }, { 80, 214, 1, 0x42 },
  { 80, 106, 1, 0x23 }, { 80, 213, 1, 0x23 },
  { 79, 106, 1, 0x42 }, { 79, 213, 1, 0x42 },
  { 79, 105, 1, 0x23 }, { 79, 214, 1, 0x23 },
  { 78, 106, 1, 0x42 }, { 78, 213, 1, 0x42 },
  { 78, 107, 1, 0x23 }, { 78, 212, 1, 0x23 },
  { 77, 107, 1, 0x42 }, { 77, 212, 1, 0x42 },
  { 77, 106, 1, 0x23 }, { 77, 213, 1, 0x23 },
  { 76, 107, 1, 0x42 }, { 76, 212, 1, 0x42 },
  { 76, 108, 1, 0x23 }, { 76, 211, 1, 0x23 },
  { 75, 108, 1, 0x42 }, { 75, 211, 1, 0x42 },
  { 75, 107, 1, 0x23 }, { 75, 212, 1, 0x23 },
  { 74, 108, 1, 0x42 }, { 74, 211, 1, 0x42 },

  /* The frame's top, colour &40. */
  { 33, 126, 1, 0x40 }, { 33, 193, 1, 0x40 },
  { 32, 126, 1, 0x40 }, { 32, 193, 1, 0x40 },
  { 31, 127, 1, 0x40 }, { 31, 192, 1, 0x40 },
  { 31, 159, 1, 0x42 }, { 31, 160, 1, 0x40 },
  { 30, 127, 1, 0x40 }, { 30, 192, 1, 0x40 },
  { 30, 128, 1, 0x40 }, { 30, 191, 1, 0x40 },
  { 30, 129, 1, 0x40 }, { 30, 190, 1, 0x40 },
  { 30, 130, 1, 0x40 }, { 30, 189, 1, 0x40 },
  { 30, 131, 1, 0x40 }, { 30, 188, 1, 0x40 },
  { 30, 160, 4, 0x40 }, { 30, 156, 4, 0x40 },
};

/**
 * $156B8: Draw the sight, the brackets and the frame, then the HUD pictures
 * round the edge (rect_copy) and the two gauges (masked).
 */
static void hud_frame(magstate_t *state)
{
  u32 r11_screen; /* (was r11) */
  size_t i;       /* span counter */
  int j;          /* pixel counter */

  r11_screen = ldr_ws(screen);
  for (i = 0; i < sizeof(sight_spans) / sizeof(sight_spans[0]); i++)
    for (j = 0; j < sight_spans[i].len; j++)
      strb(state,
           r11_screen + sight_spans[i].row * 0x140u + sight_spans[i].col +
           (u32) j,
           sight_spans[i].colour);

  rect_copy(state, r11_screen, WS + ws_hud_top_left);
  rect_copy(state, r11_screen + 0x54, WS + ws_hud_top);
  rect_copy(state, r11_screen + 0x2168, WS + ws_hud_left);
  rect_copy(state, r11_screen + 0x3434, WS + ws_hud_bottom);
  rect_copy(state, r11_screen + 0x134, WS + ws_hud_top_right);
  rect_copy_masked(state, r11_screen + 0x24A0, WS + ws_hud_gauge_l);
  rect_copy_masked(state, r11_screen + 0x2500, WS + ws_hud_gauge_r);
}

/**
 * $158E4: The score
 *
 * OS_BinaryToDecimal writes it into score_text (eight spaces first). Its
 * digits are drawn right to left as 12 x 12 sprites without their masks,
 * the last at x &98 + 6 per digit, word-aligned, then 12 pixels apart.
 */
static void hud_score(magstate_t *state)
{
  u32 r7_count; /* the digits (was r7, from r2) */
  u32 r9;       /* (was r9) */
  u32 r1_digit; /* (was r1) */

  str_ws(score_text, 0x20202020u);
  str_ws(score_text + 4, 0x20202020u);
  r7_count = os_binary_to_decimal(state,
                                  (s32) ldr_ws(score),
                                  WS + ws_score_text,
                                  8);
  r9 = (ldr_ws(screen) + 0x6D8 + r7_count * 6) & ~3u;
  while (r7_count-- > 0)
  {
    r1_digit = ldrb_ws(score_text + r7_count) - 0x30u;
    sprite12_nomask(state, r9, WS + ws_digit_sprites + r1_digit * 0x120);
    r9 -= 0xC;
  }
}

/**
 * $1595C: The message, while message_time counts down
 *
 * When the time runs out, pays out what the message announced: a special
 * power-up gives 4 specials (at most 6) and a life power-up a life (at
 * most 5), each with the sound at sounds+&14. While it lasts, message 0
 * (a new level) draws the LEVEL picture and the level's number as masked
 * 12 x 12 digits, one place to the left for two digits; message 4 draws
 * the game-over picture.
 *
 * Conv: the original calls DSym_PlayInstrPacked with r6 still holding
 * the address of the digit sprites, which is not 0, so the call waits.
 */
static void hud_message(magstate_t *state)
{
  s32 r1_time;    /* (was r1) */
  u32 r0_message; /* (was r0) */
  u32 r9;         /* (was r9) */
  u32 r8_text;    /* (was r8) */
  u32 r0_ch;      /* (was r0) */
  s32 r0_count;   /* (was r0) */

  r1_time = (s32) ldr_ws(message_time);
  if (r1_time <= 0)
    return;
  str_ws(message_time, (u32) --r1_time);
  if (r1_time == 0)
  {
    if (ldrb_ws(got_specials) != 0)
    {
      dsym_play_instr_packed(state, 2, ldr_ws(sounds + 0x14), 5, 1);
      strb_ws(got_specials, 0);
      r0_count = (s32) ldr_ws(specials) + 4;
      if (r0_count > 6)
        r0_count = 6;
      str_ws(specials, (u32) r0_count);
    }
    if (ldrb_ws(got_life) != 0)
    {
      dsym_play_instr_packed(state, 2, ldr_ws(sounds + 0x14), 5, 1);
      strb_ws(got_life, 0);
      r0_count = (s32) ldr_ws(lives) + 1;
      if (r0_count > 5)
        r0_count = 5;
      str_ws(lives, (u32) r0_count);
    }
  }

  r0_message = ldr_ws(message);
  if (r0_message == 0)
  {
    r9 = ldr_ws(screen) + 0x4B00 +
         ((s32) ldr_ws(level) < 0xA ? 0x78u : 0x74u);
    r9      = rect_copy_masked(state, r9, WS + ws_level_picture);
    r8_text = WS + ws_level_text;
    r9      = r9 - 0xF00 + 0x38;
    for (;;)
    {
      r0_ch = ldrb(state, r8_text++);
      if (r0_ch == 0xFF)
        break;
      r9 += 0xC;
      sprite12_masked(state,
                      r9,
                      WS + ws_digit_sprites + (r0_ch - 0x30) * 0x120);
    }
  }
  else if (r0_message == 4)
  {
    rect_copy_masked(state,
                     ldr_ws(screen) + 0x4B68,
                     WS + ws_game_over_picture);
  }
}

/**
 * $15A9C: The shield bar, the lives, the specials and the power-up lamps
 *
 * The shield bar is drawn on the HUD picture: (96 - strength) pixels of it
 * are blanked from its right end, four at a time, on four rows (a
 * destroyed ship's strength counts as -6). Each life is an icon, which
 * depends on the ship type, and a 4-pixel gap; each special an icon on
 * the row below; the rest of each row is cleared. The lamps show the
 * special, drone, thrust, rapid fire and life power-ups lit or unlit.
 *
 * Conv: the original loads the first four flags with one LDR at the
 * unaligned &173, which the ARM rotates into the bytes at &173, &170, &171
 * and &172; here four byte loads.
 */
static void hud_status(magstate_t *state)
{
  u32 r11_screen;  /* (was r11) */
  s32 r0_blank;    /* (was r0) */
  u32 r9;          /* (was r9) */
  u32 r10_lamps;   /* (was r10) */
  u32 sp_icon;     /* (was sp) */
  s32 r6_count;    /* (was r6) */
  int i;           /* lamp counter */
  int row;         /* row counter */

  /* Lamp flags, in the order of the unaligned load. */
  const u32 lamp_flag[4] =
  {
    ws_got_specials, ws_got_drone, ws_got_thrust, ws_got_rapid
  };

  r11_screen = ldr_ws(screen);

  r0_blank = (s32) ldr(state,
                       ldr_ws(objects) + obj_SHIELD);
  if (r0_blank < 0)
    r0_blank = -6;
  r0_blank = 0x60 - r0_blank;
  r9       = r11_screen + 0x424;
  while ((r0_blank -= 4) >= 0)
  {
    str(state, r9 + 0x140, 0);
    str(state, r9 + 0x280, 0);
    str(state, r9 + 0x3C0, 0);
    str(state, r9, 0);
    r9 -= 4;
  }

  /* Lives. */
  r9        = r11_screen + 0xEC;
  r10_lamps = WS + ws_lamp_sprites;
  sp_icon   = ldr_ws(ship) == 0 ? WS + ws_life_sprite_a
                                : WS + ws_life_sprite_b;
  for (r6_count = (s32) ldr_ws(lives); --r6_count >= 0; )
  {
    block12_copy(state, r9, sp_icon);
    r9 += 0xC;
    for (row = 0; row < 12; row++)
      str(state, r9 + (u32) row * 0x140, 0);
    r9 += 4;
  }
  clear_rect12(state, r9, (s32) (r11_screen + 0x134 - r9));

  /* Specials. */
  r9 = r11_screen + 0x112C;
  for (r6_count = (s32) ldr_ws(specials); --r6_count >= 0; )
  {
    block12_copy(state, r9, r10_lamps + 0x90);
    r9 += 0xC;
  }
  clear_rect12(state, r9, (s32) (r11_screen + 0x1174 - r9));

  /* The lamps: unlit at +&120 n, lit at +&120 n + &90. */
  r9 = r11_screen + 0x22B4;
  for (i = 0; i < 4; i++)
  {
    sp_icon = r10_lamps + (u32) i * 0x120 +
              (ldrb(state, WS + lamp_flag[i]) != 0 ? 0x90u : 0);
    block12_copy(state, r9, sp_icon);
    r9 += 0xC;
  }
  sp_icon = r10_lamps + (ldrb_ws(got_life) != 0 ? 0x510u : 0x480u);
  if (ldr_ws(ship) == 1)
    sp_icon += 0x120;
  block12_copy(state, r9, sp_icon);

  /* Clear round the lamps: two rows below, a column right and three rows
   * above. */
  clear_words(state, r11_screen + 0x31B4, 16);
  clear_words(state, r11_screen + 0x32F4, 16);
  clear_words(state, r11_screen + 0x30B0, 1);
  for (row = 0; row < 11; row++)
    str(state, r11_screen + 0x2F70 - (u32) row * 0x140, 0);
  clear_words(state, r11_screen + 0x2174, 16);
  clear_words(state, r11_screen + 0x202C, 18);
  clear_words(state, r11_screen + 0x0FEC, 18);
}

/**
 * $15CE4: One list of the objects beside the radar, and their blips
 *
 * Each object gets its icon (+&1A) in a bracket of colour &42, right to
 * left. After five icons the next row starts 16 rows down.
 *
 * Quirk: the counter restarts at 6, not 5, so the later rows hold six
 * icons and each starts 16 pixels further left than the one before.
 *
 * Each object inside the radar's range then gets a blip: its view-space
 * position / (128, 256, 256) gives the floor point (x, z) and the height
 * y. A two-pixel dot goes at the height and a stalk from it to the floor.
 *
 * Quirk: with height 0 the stalk goes one row up and back, and its last
 * pixel covers the dot's first.
 *
 * \param[in]     state The game.
 * \param[in]     r8_list The list. (was r8)
 * \param[in,out] r9 The next icon's screen address. (was r9)
 * \param[in]     enemies For the enemies: skip an icon of &FF, and colour
 *                        the blips by type.
 */
static void hud_radar_list(magstate_t *state,
                           u32 r8_list, u32 *r9, int enemies)
{
  u32 r6_obj;    /* (was r6) */
  u32 sp_icon;   /* (was sp) */
  u32 r3_addr;   /* the bracket (was r3) */
  int i;         /* row counter */
  s32 r0_count;  /* (was r0) */
  u32 r3_view;   /* (was r3) */
  s32 r0_x;      /* (was r0) */
  s32 r1_y;      /* (was r1) */
  s32 r2_z;      /* (was r2) */
  u32 r5_floor;  /* (was r5) */
  u32 r3_colour; /* (was r3) */

  /* The bracket's sides, rows relative to the icon. */
  static const int side_rows[6] = { -1, 0, 1, 11, 12, 13 };

  for (;;)
  {
    r6_obj = ldr(state, r8_list);
    if (r6_obj == END_MARKER)
      return;
    sp_icon = ldrb(state, r6_obj + 0x1A);
    if (enemies && sp_icon == 0xFF)
    {
      r8_list += 4;
      continue;
    }
    sprite12_masked(state, *r9, WS + ws_icon_sprites + sp_icon * 0x120);

    /* The bracket. */
    r3_addr = *r9 - 2 - 0x280;
    for (i = 0; i < 2; i++)
    {
      strb(state, r3_addr + 0x1, 0x42);
      strb(state, r3_addr + 0x2, 0x42);
      strb(state, r3_addr + 0x3, 0x42);
      strb(state, r3_addr + 0xD, 0x42);
      strb(state, r3_addr + 0xE, 0x42);
      strb(state, r3_addr + 0xF, 0x42);
      r3_addr += 16 * 0x140;
    }
    r3_addr = *r9 - 2;
    for (i = 0; i < 6; i++)
    {
      strb(state, r3_addr + (u32) (side_rows[i] * 0x140) + 0x10, 0x42);
      strb(state, r3_addr + (u32) (side_rows[i] * 0x140), 0x42);
    }

    r0_count = (s32) ldr_ws(scratch) - 1;
    if (r0_count == 0)
    {
      r0_count = 6;
      *r9     += 0x1450;
    }
    else
    {
      *r9 -= 0x10;
    }
    str_ws(scratch, (u32) r0_count);

    /* The blip. */
    r8_list += 4;
    r3_view  = r6_obj + ldr(state, r6_obj + 0xC);
    r0_x     = asr_reg((s32) ldr(state, r3_view), 7);
    r1_y     = asr_reg((s32) ldr(state, r3_view + 4), 8);
    r2_z     = asr_reg((s32) ldr(state, r3_view + 8), 8);
    if (r0_x >= 0x40 || r0_x <= -0x40)
      continue;
    if (r2_z >= 0x20 || r2_z <= -0x20)
      continue;
    if (r1_y + r2_z >= 0x30 || r1_y + r2_z <= -0x40)
      continue;
    r1_y     = -0x140 * r1_y;
    r2_z     = 0x140 * r2_z;
    r5_floor = ldr_ws(screen) + 0x41A0 + (u32) r0_x - (u32) r2_z;
    if (!enemies)
      r3_colour = 0xDF;
    else if (ldrb(state, r6_obj + obj_TYPE) < 0xA)
      r3_colour = 0x17;
    else
      r3_colour = 0xEB;
    strb(state, r5_floor + (u32) r1_y, (u8) r3_colour);
    strb(state, r5_floor + (u32) r1_y + 1, (u8) r3_colour);
    r3_colour = enemies ? 0xD0 : 0xB2;
    do
    {
      if (r1_y >= 0)
        r1_y -= 0x140;
      else
        r1_y += 0x140;
      strb(state, r5_floor + (u32) r1_y, (u8) r3_colour);
    }
    while (r1_y != 0);
  }
}

/**
 * $15FAC: The target marker
 *
 * With specials left: the target's (the ship's when there is none)
 * projected position goes to target_x and target_y. Within +/-&64 of the
 * centre, a cross with a gap marks it: colour &17 while locked on, else
 * &57 with the special key held and &A3 without.
 */
static void hud_target(magstate_t *state)
{
  u32 r10_target; /* (was r10) */
  u32 r8_obj;     /* (was r8) */
  s32 r0_x;       /* (was r0) */
  s32 r1_y;       /* (was r1) */
  u32 r11_addr;   /* (was r11) */
  u8 r2_colour;   /* (was r2) */
  int i;          /* pixel counter */

  if ((s32) ldr_ws(specials) <= 0)
    return;
  r10_target = ldr_ws(target);
  r8_obj     = ldr(state, WS + ws_objects + r10_target * 4);
  if (ldrb(state, r8_obj + obj_ACTIVE) == 0)
    return;
  r8_obj += ldr(state, r8_obj + 0x10);
  r0_x    = (s32) ldr(state, r8_obj);
  r1_y    = (s32) ldr(state, r8_obj + 4);
  str_ws(target_x, (u32) r0_x);
  str_ws(target_y, (u32) r1_y);
  r1_y = -r1_y;
  if (r0_x > 0x64 || r0_x < -0x64 || r1_y > 0x64 || r1_y < -0x64)
    return;
  r11_addr = ldr_ws(screen) + 0xA0A0 + (u32) (r1_y * 0x140 + r0_x);
  if (r10_target != 0)
    r2_colour = 0x17;
  else
    r2_colour = inkey(state, ldr_ws(special_key)) ? 0x57 : 0xA3;
  for (i = 2; i <= 6; i++)
  {
    strb(state, r11_addr + (u32) i, r2_colour);
    strb(state, r11_addr - (u32) i, r2_colour);
  }
  for (i = 2; i <= 5; i++)
  {
    strb(state, r11_addr + (u32) i * 0x140, r2_colour);
    strb(state, r11_addr - (u32) i * 0x140, r2_colour);
  }
}

/**
 * $156AC: The HUD, in a game (game_state 1)
 *
 * The sight and frame, the pictures, the score, the message, the status
 * icons, the level number, the radar's object lists (rocks, then
 * enemies) with their blips and the target marker.
 */
static void draw_hud(magstate_t *state)
{
  u32 r9; /* (was r9) */

  hud_frame(state);
  hud_score(state);
  hud_message(state);
  hud_status(state);
  text_plot(state, ldr_ws(screen) + 0xC8, WS + ws_level_line + 0xE);
  str_ws(scratch, 5);
  r9 = ldr_ws(screen) + 0x1944;
  hud_radar_list(state, WS + ws_rocks, &r9, 0);
  hud_radar_list(state, WS + ws_enemies, &r9, 1);
  hud_target(state);
}

/* ----- The title screen -------------------------------------------------- */

/**
 * $1718C: Look up a sine in sin_table
 *
 * The angle is in units of 2^-12 of a half turn's half: &1000 is 90
 * degrees, and the angle is in -&1000 to &3000. An angle over &1000 is
 * folded back (&2000 - a) and a negative one negated, which negates the
 * result. Each entry is a float: an 8-bit exponent over a 17-bit signed
 * mantissa; the result is an integer x 2^8.
 *
 * \param[in] state The game.
 * \param[in] angle The angle. (was r3, r4, r0 or r6)
 *
 * \return The sine x 2^8.
 */
static s32 sin_lookup(magstate_t *state, s32 angle)
{
  int neg;    /* the angle is negative (the N flag) */
  u32 word;   /* the table entry */
  s32 m;      /* its mantissa */

  if (angle > 0x1000)
    angle = 0x2000 - angle;
  neg = angle < 0;
  if (neg)
    angle = -angle;
  word = ldr(state, WS + ws_sin_table + (u32) angle * 4);
  m    = asr_reg((s32) (word << 15), 15);
  if (neg)
    m = -m;
  return asr_reg(m, (word >> 24) - 8);
}

/**
 * $17150: Spin and draw a model on the title screen
 *
 * The block (16 bytes, then two angles and their rates) gives the model
 * as an offset from the program's start (+0), its screen position (+4,
 * +8), its scale (+&C), the first angle and its rate (+&10, +&14) and the
 * second angle and its rate (+&18, +&1C). Each angle moves on by its rate
 * and wraps from &3000 to -&1000.
 *
 * Each model vertex (+&D4) is turned about y by the first angle, then
 * about x by the second, into the world array (header +8), each step
 * x 2^-8. It is pushed &2000 away into the view array (+&C) and projected
 * to the screen array (+&10) by the scale x 2^-10 and the screen
 * position: there is no perspective divide. Then faces_add adds the
 * visible faces.
 *
 * Conv: the multiplies are MUL and MLA: their sums wrap at 32 bits.
 *
 * \param[in] state The game.
 * \param[in] sp    The block. (was sp)
 */
static void object_transform(magstate_t *state, u32 sp)
{
  u32 r8_model;  /* (was r8) */
  s32 r3_angle;  /* (was r3) */
  s32 r4_sin1;   /* (was r4) */
  s32 r5_cos1;   /* (was r5) */
  s32 r0_angle;  /* (was r0) */
  s32 r6_sin2;   /* (was r6) */
  s32 r7_cos2;   /* (was r7) */
  u32 r9_in;     /* (was r9) */
  u32 r10_out;   /* (was r10) */
  u32 r11_out;   /* (was r11) */
  s32 x;         /* (was r0) */
  s32 y;         /* (was r1) */
  s32 z;         /* (was r2) */
  s32 r3;        /* (was r3) */
  s32 r4_xoff;   /* (was r4) */
  s32 r5_yoff;   /* (was r5) */
  s32 r6_scale;  /* (was r6) */

  r8_model = ldr(state, sp) + BASE;

  r3_angle = (s32) (ldr(state, sp + 0x10) + ldr(state, sp + 0x14));
  if (r3_angle > 0x3000)
    r3_angle -= 0x4000;
  str(state, sp + 0x10, (u32) r3_angle);
  r4_sin1  = sin_lookup(state, r3_angle);
  r3_angle += 0x1000;
  if (r3_angle > 0x3000)
    r3_angle -= 0x4000;
  r5_cos1 = sin_lookup(state, r3_angle);

  r0_angle = (s32) (ldr(state, sp + 0x18) + ldr(state, sp + 0x1C));
  if (r0_angle > 0x3000)
    r0_angle -= 0x4000;
  str(state, sp + 0x18, (u32) r0_angle);
  r6_sin2  = sin_lookup(state, r0_angle);
  r0_angle += 0x1000;
  if (r0_angle > 0x3000)
    r0_angle -= 0x4000;
  r7_cos2 = sin_lookup(state, r0_angle);

  /* Turn into the world array. */
  r9_in   = r8_model + 0xD4;
  r10_out = r8_model + ldr(state, r8_model + 8);
  for (;; r9_in += 12, r10_out += 12)
  {
    x = (s32) ldr(state, r9_in);
    if ((u32) x == END_MARKER)
      break;
    y  = (s32) ldr(state, r9_in + 4);
    z  = (s32) ldr(state, r9_in + 8);
    r3 = (s32) ((u32) x * (u32) r5_cos1 - (u32) z * (u32) r4_sin1);
    z  = asr_reg((s32) ((u32) r5_cos1 * (u32) z + (u32) x * (u32) r4_sin1),
                 8);
    x  = asr_reg(r3, 8);
    r3 = (s32) ((u32) z * (u32) r7_cos2 - (u32) y * (u32) r6_sin2);
    y  = asr_reg((s32) ((u32) r7_cos2 * (u32) y + (u32) z * (u32) r6_sin2),
                 8);
    z  = asr_reg(r3, 8);
    str(state, r10_out, (u32) x);
    str(state, r10_out + 4, (u32) y);
    str(state, r10_out + 8, (u32) z);
  }

  /* Push away and project. */
  r9_in    = r8_model + ldr(state, r8_model + 8);
  r10_out  = r8_model + ldr(state, r8_model + 0xC);
  r11_out  = r8_model + ldr(state, r8_model + 0x10);
  r4_xoff  = (s32) ldr(state, sp + 4);
  r5_yoff  = (s32) ldr(state, sp + 8);
  r6_scale = (s32) ldr(state, sp + 0xC);
  for (;; r9_in += 12, r10_out += 12, r11_out += 12)
  {
    x = (s32) ldr(state, r9_in);
    if ((u32) x == END_MARKER)
      break;
    y = (s32) ldr(state, r9_in + 4);
    z = (s32) (ldr(state, r9_in + 8) + 0x2000);
    str(state, r10_out, (u32) x);
    str(state, r10_out + 4, (u32) y);
    str(state, r10_out + 8, (u32) z);
    x = asr_reg((s32) ((u32) r6_scale * (u32) x), 10) + r4_xoff;
    y = asr_reg((s32) ((u32) r6_scale * (u32) y), 10) + r5_yoff;
    str(state, r11_out, (u32) x);
    str(state, r11_out + 4, (u32) y);
    str(state, r11_out + 8, (u32) z);
  }

  faces_add(state, r8_model);
}

/**
 * $16100: Start a game, once the music has faded out
 *
 * Pauses the music, sets it up for play (sample rate &30, four voices)
 * and fades it back up to &28. Level -1 with the wave finished, so the
 * next frame starts level 0. Two lives, no score and no specials. The
 * ship is the only active object, at full strength and not turning. Sets
 * the demo's time limit and puts the mouse at 0, 0.
 *
 * Conv: the original waits &80000 loops after the pause; here it does
 * not.
 *
 * Conv: the original calls DSym_Vol with r1 left over from the calls
 * before; DSym_Vol reads only r0.
 *
 * Conv: the original always starts at level 0; here the host can choose
 * the level (start_level, 0 unless set).
 *
 * \param[in] state  The game.
 * \param[in] r8_obj The ship, objects[0]. (was r8)
 */
static void play_start(magstate_t *state, u32 r8_obj)
{
  dsym_call(state, DSym_Pause, 0, 0, 0);
  dsym_call(state, DSym_SampleRate, 0x30, 0, 0);
  dsym_call(state, DSym_Voices, 4, 0, 0);
  dsym_call(state, DSym_Configure, 0, 0, 0);
  dsym_call(state, DSym_FlushOutput, 0, 0, 0);
  str_ws(volume_target, 0x28);
  str_ws(volume, 0x28);
  dsym_call(state, DSym_Vol, 0x28, 0, 0);

  str_ws(game_state, 1);
  str_ws(level, state->start_level - 1);
  str_ws(message_time, 0xFFFFFFFFu);
  str_ws(wave_pos, 0x10);
  str_ws(spawn_timer, 0x32);
  str_ws(countdown, 0x32);
  str_ws(lives, 2);
  str_ws(score, 0);
  str_ws(specials, 0);
  str_ws(target, 0);
  str_ws(view_z_rest, 0x17C);
  str_ws(view_z, (u32) -0x33);
  str_ws(view_y, (u32) -0xB5);
  str_ws(view_z_rate, 0);

  str_ws(score_text, 0x20202020u);
  str_ws(score_text + 4, 0x20202020u);
  strb(state, r8_obj + obj_ACTIVE, 1);
  str_ws(active, r8_obj);
  str_ws(active_end, END_MARKER);
  str(state, r8_obj + obj_SHIELD, ldr(state, r8_obj + obj_STRENGTH));
  str(state, r8_obj + obj_ROLL, 0);
  str(state, r8_obj + obj_YAW, 0);

  if (!FULL)
    str_ws(demo_time, 0x640 + (ldr_ws(rng) >> 22));
  str(state, r8_obj + obj_PITCH, 0);
  str(state, r8_obj + obj_YAW, 0);
  str_ws(scratch, 3);
  str_ws(scratch + 4, 0);
  str_ws(scratch + 8, 0);
  os_word(state, 0x15, WS + ws_scratch);
}

/** Draw a menu row with text_shadow when it is chosen, else text_plot. */
static u32 menu_text(magstate_t *state, u32 r9, u32 sp, int chosen)
{
  return chosen ? text_shadow(state, r9, sp) : text_plot(state, r9, sp);
}

/**
 * $162C8: The title page's text
 *
 * Page 0 the credits, page 1 the high scores, page 2 the variations menu
 * with the chosen row and its value drawn as silhouettes. Each string
 * goes on from where the last ended.
 *
 * Conv: on page 2 the original draws each value with the flags of the
 * row's test still set (a BL returns with MOVS pc, lr, which restores
 * them), so a value is a silhouette with its row.
 *
 * \param[in] state      The game.
 * \param[in] r11_page   The page. (was r11)
 */
static void title_text(magstate_t *state, u32 r11_page)
{
  u32 r5_texts; /* (was r5) */
  u32 r9;       /* (was r9) */
  u32 r0_row;   /* (was r0) */

  r5_texts = WS + ws_level_line;
  if (r11_page == 0)
  {
    r9 = ldr_ws(screen) + 0x8C44;
    r9 = text_plot(state, r9, r5_texts + 0xA0);
    r9 = text_plot(state, r9 - 0xB4 + 0x1400, r5_texts + 0xE0);
    r9 = text_plot(state, r9 - 0x84 + 0x2800, r5_texts + 0xC0);
    r9 = text_plot(state, r9 - 0x8C + 0x1400, r5_texts + 0x100);
    r9 = text_plot(state, r9 - 0xA8 + 0x2800, r5_texts + 0x1C0);
    text_plot(state, r9 - 0xB4 + 0x1400, r5_texts + 0x1E0);
  }
  else if (r11_page == 1)
  {
    r9 = ldr_ws(screen) + 0x8750;
    r9 = text_plot(state, r9, r5_texts + 0x20);
    r9 = text_plot(state, r9 - 0x78 + 0x2300, r5_texts + 0x120);
    r9 = text_plot(state, r9 + 0x1948, r5_texts + 0x140);
    r9 = text_plot(state, r9 + 0x1948, r5_texts + 0x160);
    text_plot(state, r9 + 0x4608, r5_texts + 0x180);
  }
  else if (r11_page == 2)
  {
    r0_row = ldr_ws(menu_row);
    r9     = ldr_ws(screen) + 0x8764;
    r9     = text_plot(state, r9, r5_texts + 0x3A0);
    r9     = menu_text(state, r9 - 0x78 + 0x4100, r5_texts + 0x3C0,
                       r0_row == 0);
    r9     = menu_text(state, r9 - 0x60 + 0x2800 - 4, r5_texts + 0x3E0,
                       r0_row == 1);
    r9     = menu_text(state, r9 - 0x5C + 0x1900, r5_texts + 0x400,
                       r0_row == 2);
    r9     = menu_text(state, r9,
                       WS + ws_hex_digits +
                       (u32) asr_reg((s32) ldr_ws(turn_speed), 3) * 2,
                       r0_row == 2);
    r9     = menu_text(state, r9 - 0x78 + 0x1900, r5_texts + 0x460,
                       r0_row == 3);
    menu_text(state, r9,
              WS + ws_hex_digits +
              (u32) asr_reg((s32) (0x100 - ldr_ws(inertia)), 3) * 2,
              r0_row == 3);
  }
}

/** Set the control keys and the inertia for a control method. */
static void set_keys(magstate_t *state,
                     u32 fire, u32 thrust, u32 special, u32 inertia)
{
  str_ws(fire_key, fire);
  str_ws(thrust_key, thrust);
  str_ws(special_key, special);
  str_ws(inertia, inertia);
}

/**
 * $16484: The variations menu, on title page 2
 *
 * Cursor Up and Down choose a row (menu_row, wrapping 0 to 3); Cursor
 * Left and Right change it. Row 0 swaps the ship (with an animation),
 * row 1 the control method (0 to 4, wrapping), row 2 the turn speed (8 to
 * &40 in eights, which also sets the mouse's multipliers to speed / 8)
 * and row 3 the inertia (&C0 to &100 in eights; Right lowers it). The
 * keys repeat every 5 frames (spawn_timer is the repeat timer here), and
 * each restarts the page's countdown at &64.
 *
 * The control methods: 0 mouse (Adjust fires, Select thrusts, Menu
 * launches a special; inertia &100), 1 to 3 Acorn joystick, RTFM joystick
 * and keyboard set A (Return fires, Space thrusts; turn_keys_3; inertia
 * &F8) and 4 keyboard set B (turn_keys_4; inertia &F8).
 */
static void options_menu(magstate_t *state)
{
  s32 r0_timer;   /* (was r0) */
  s32 r6_row;     /* (was r6) */
  int r4_right;   /* (was r4) */
  int r5_left;    /* (was r5) */
  s32 r1_old;     /* (was r1) */
  s32 r0_new;     /* (was r0) */

  r0_timer = (s32) ldr_ws(spawn_timer) - 1;
  str_ws(spawn_timer, (u32) r0_timer);
  if (r0_timer >= 0)
    return;

  r6_row = (s32) ldr_ws(menu_row);
  if (inkey(state, 0xFFFFFFC6u)) /* INKEY -58: Cursor Up */
  {
    str_ws(countdown, 0x64);
    r6_row--;
    str_ws(spawn_timer, 5);
  }
  if (inkey(state, 0xFFFFFFD6u)) /* INKEY -42: Cursor Down */
  {
    str_ws(countdown, 0x64);
    r6_row++;
    str_ws(spawn_timer, 5);
  }
  if (r6_row < 0)
    r6_row = 3;
  if (r6_row >= 4)
    r6_row = 0;
  str_ws(menu_row, (u32) r6_row);
  r4_right = inkey(state, 0xFFFFFF86u); /* INKEY -122: Cursor Right */
  if (r4_right)
  {
    str_ws(countdown, 0x64);
    str_ws(spawn_timer, 5);
  }
  r5_left = inkey(state, 0xFFFFFFE6u); /* INKEY -26: Cursor Left */
  if (r5_left)
  {
    str_ws(countdown, 0x64);
    str_ws(spawn_timer, 5);
  }

  if (r6_row == 1)
  {
    r1_old = (s32) ldr_ws(control);
    r0_new = r1_old;
    if (r4_right)
      r0_new = r1_old + 1;
    if (r5_left)
      r0_new = r1_old - 1;
    if (r0_new == r1_old)
      return;
    if (r0_new > 4)
      r0_new = 0;
    if (r0_new < 0)
      r0_new = 4;
    if (r0_new == 0)
    {
      set_keys(state, ~0xBu, ~0x9u, ~0xAu, 0x100);
    }
    else if (r0_new <= 3)
    {
      set_keys(state, ~0x49u, ~0x62u, ~0x0u, 0xF8);
      str_ws(turn_keys, ldr_ws(turn_keys_3));
    }
    else
    {
      set_keys(state, ~0x41u, ~0x62u, ~0x68u, 0xF8);
      str_ws(turn_keys, ldr_ws(turn_keys_4));
    }
    str_ws(control, (u32) r0_new);
  }
  else if (r6_row == 2)
  {
    r0_new = (s32) ldr_ws(turn_speed);
    if (r4_right)
      r0_new += 8;
    if (r5_left)
      r0_new -= 8;
    if (r0_new > 0x40)
      r0_new = 0x40;
    if (r0_new < 8)
      r0_new = 8;
    str_ws(turn_speed, (u32) r0_new);
    strb_ws(scratch, 2);
    strb_ws(scratch + 1, (u8) (r0_new >> 3));
    strb_ws(scratch + 2, (u8) (r0_new >> 3));
    os_word(state, 0x15, WS + ws_scratch);
  }
  else if (r6_row == 3)
  {
    r0_new = (s32) ldr_ws(inertia);
    if (r4_right)
      r0_new -= 8;
    if (r5_left)
      r0_new += 8;
    if (r0_new < 0xC0)
      r0_new = 0xC0;
    if (r0_new > 0x100)
      r0_new = 0x100;
    str_ws(inertia, (u32) r0_new);
  }
  else if (r6_row == 0)
  {
    if (r4_right || r5_left)
      str_ws(ship_anim, (u32) -2);
  }
}

/**
 * $166A8: The ship on the variations page, and the control method
 *
 * The current ship's model is drawn at a scale (block +&C). When
 * ship_anim is -2 it shrinks by 13 a frame; under &A the ship changes and
 * ship_anim becomes 1, so the new model grows by 12 a frame from &B
 * until it would pass &A0. Then the control method's name and picture.
 *
 * Changing ship swaps objects[0] and [1] (and their indices +&20), makes
 * the new ship the only active object and copies the old one's
 * velocity, position, matrix and turn rates to it, at full strength.
 *
 * Conv: on the frame of the change the original stores the scale &B in
 * the old model's block and draws the old model.
 */
static void ship_select(magstate_t *state)
{
  u32 sp_block;   /* (was sp) */
  s32 r0_anim;    /* (was r0) */
  s32 r1_step;    /* (was r1) */
  s32 r0_scale;   /* (was r0) */
  u32 r8_new;     /* (was r8) */
  u32 r9_old;     /* (was r9) */
  int i;          /* word counter */
  u32 r9;         /* (was r9) */
  u32 r0_control; /* (was r0) */
  u32 r5_picture; /* (was r5) */
  u32 sp_text;    /* (was sp) */

  sp_block = ldr_ws(ship) == 0 ? WS + ws_ship_model_a
                               : WS + ws_ship_model_b;
  r0_anim  = (s32) ldr_ws(ship_anim);
  r1_step  = r0_anim == 0 ? 0 : r0_anim > 0 ? 0xC : -0xD;
  r0_scale = (s32) ldr(state, sp_block + 0xC) + r1_step;
  if (r0_scale > 0xA0)
  {
    r0_scale -= r1_step;
    str_ws(ship_anim, 0);
  }
  if (r0_scale < 0xA)
  {
    str_ws(ship_anim, 1);
    str_ws(ship, ldr_ws(ship) ^ 1);
    r9_old = ldr_ws(objects);
    r8_new = ldr_ws(objects + 4);
    str_ws(objects, r8_new);
    str_ws(objects + 4, r9_old);
    str(state, r8_new + 0x20, 0);
    str(state, r9_old + 0x20, 1);
    str_ws(active, r8_new);
    str_ws(active_end, END_MARKER);
    for (i = 0; i < 6; i++)
    {
      str(state, r8_new + obj_VELOCITY + (u32) i * 4,
          ldr(state, r9_old + obj_VELOCITY + (u32) i * 4));
      str(state, r8_new + obj_POSITION + (u32) i * 4,
          ldr(state, r9_old + obj_POSITION + (u32) i * 4));
    }
    for (i = 0; i < 18; i++)
      str(state, r8_new + obj_MATRIX + (u32) i * 4,
          ldr(state, r9_old + obj_MATRIX + (u32) i * 4));
    for (i = 0; i < 3; i++)
      str(state, r8_new + obj_PITCH + (u32) i * 4,
          ldr(state, r9_old + obj_PITCH + (u32) i * 4));
    str(state, r8_new + obj_SHIELD, ldr(state, r8_new + obj_STRENGTH));
    strb(state, r8_new + obj_ACTIVE, 1);
    r0_scale = 0xB;
  }
  str(state, sp_block + 0xC, (u32) r0_scale);
  object_transform(state, sp_block);

  r9         = ldr_ws(screen) + 0xD8D8;
  r0_control = ldr_ws(control);
  if (r0_control == 0)
  {
    r5_picture = WS + ws_mouse_picture;
    sp_text    = WS + ws_control_texts + 0xA0;
  }
  else if (r0_control == 1)
  {
    r5_picture = WS + ws_acorn_picture;
    sp_text    = WS + ws_control_texts;
  }
  else if (r0_control == 2)
  {
    r5_picture = WS + ws_rtfm_picture;
    sp_text    = WS + ws_control_texts + 0x20;
  }
  else
  {
    r9        -= 8;
    r5_picture = WS + ws_keys_picture;
    sp_text    = WS + ws_control_texts + (r0_control == 3 ? 0x60u : 0x80u);
  }
  r9 = text_plot(state, r9, sp_text);
  rect_copy_masked(state, r9 - 0x70, r5_picture);
}

/**
 * $182D4: The cheat (full game)
 *
 * Scan the keyboard (OS_Byte &7A); the next letter of cheat_keys moves
 * cheat_pos on, the last one (still held) is ignored, any other key ends
 * the check (cheat_pos &14). After 17 letters: cheat := 1 and a palette
 * flash (&A).
 */
static void title_cheat(magstate_t *state)
{
  u32 r3_pos;  /* cheat_pos (was r3) */
  u32 r4_next; /* the next letter's key number (was r4) */
  u32 r5_last; /* the last letter's key number (was r5) */
  u32 r1_key;  /* the key down (was r1) */
  u32 r2;

  r3_pos = ldr_ws(cheat_pos);
  if ((s32) r3_pos >= 0x12)
    return;
  r4_next = ldrb(state, WS + ws_cheat_keys + r3_pos) - 1;
  r5_last = ldrb(state, WS + ws_cheat_keys + r3_pos - 1) - 1;
  r1_key  = 0;
  r2      = 0;
  os_byte(state, 0x7A, &r1_key, &r2);
  if (r1_key == 0xFF || r1_key == r5_last)
    return;
  if (r1_key != r4_next)
  {
    str_ws(cheat_pos, 0x14);
    return;
  }
  r3_pos++;
  str_ws(cheat_pos, r3_pos);
  if ((s32) r3_pos >= 0x11)
  {
    str_ws(cheat, 1);
    str_ws(flash, 0xA);
  }
}

/**
 * $18358: The title camera (full game)
 *
 * view_y falls by 3 a frame to -&800 and view_z moves by view_z_rate -9.
 * When view_z reaches 0 to &A (the camera has come back in after name
 * entry), the active list is just the ship again and view_z is -&C9.
 */
static void title_camera(magstate_t *state)
{
  s32 r0_view; /* view_y or view_z (was r0) */

  r0_view = (s32) ldr_ws(view_y);
  if (r0_view > -0x800)
    str_ws(view_y, (u32) (r0_view - 3));
  str_ws(view_z_rate, (u32) -9);
  r0_view = (s32) ldr_ws(view_z);
  if (r0_view > 0xA || r0_view < 0)
    return;
  str_ws(active, ldr_ws(objects));
  str_ws(active_end, END_MARKER);
  str_ws(view_z, (u32) ~0xC8u);
}

/**
 * $16098: The title screen (game_state 0)
 *
 * Fire (or the joystick's) fades the music out (volume_target 0); once
 * it has faded, play_start starts a game. Until then, each frame: a new
 * face list with the spinning title model, then the page. Space goes to
 * page 2, the variations menu, for &8C frames; otherwise the page changes
 * between 0 and 1 every &96 frames. Page 2 also runs the menu and draws
 * the ship and the control method.
 *
 * Conv: there is no Joystick module, so XJoystick_Read returns an error
 * (V set) and the original goes on; here it is left out.
 */
static void title_screen(magstate_t *state)
{
  u32 r8_ship;   /* (was r8) */
  s32 r0_count;  /* (was r0) */
  u32 r11_page;  /* (was r11) */

  r8_ship = ldr_ws(objects);
  if (inkey(state, ldr_ws(fire_key)))
    str_ws(volume_target, 0);
  if (ldr_ws(control) == 2 && (joystick_read(state) & 0x10) != 0)
    str_ws(volume_target, 0);

  if (ldr_ws(volume) == 0)
  {
    play_start(state, r8_ship);
    return;
  }

  if (FULL)
    title_cheat(state);

  str_ws(face_list, WS + ws_face_store);
  str_ws(face_store, END_MARKER);
  str_ws(face_store + 4, END_MARKER);
  if (FULL)
    title_camera(state);
  object_transform(state, WS + ws_title_model);
  if (inkey(state, 0xFFFFFF9Du)) /* INKEY -99: Space */
  {
    str_ws(title_page, 2);
    str_ws(countdown, 0x8C);
  }

  r0_count = (s32) ldr_ws(countdown) - 1;
  str_ws(countdown, (u32) r0_count);
  r11_page = ldr_ws(title_page);
  if (r0_count < 0)
  {
    str_ws(countdown, 0x96);
    r11_page++;
    if ((s32) r11_page > 1)
      r11_page = 0;
    str_ws(title_page, r11_page);
  }

  title_text(state, r11_page);
  if (r11_page == 2)
  {
    options_menu(state);
    ship_select(state);
  }
}

/**
 * $13BA0: Draw the scene
 *
 * The stars (unless the screen flashes), the dust, the face sort, in the
 * attract mode (game_state 0) the title, then the faces and the HUD in a
 * game (game_state 1) or the title screen in the attract mode.
 *
 * \return The next section: frame_end.
 */
static section_t draw_scene(magstate_t *state)
{
  if ((s32) ldr_ws(flash) < 4)
    draw_stars(state);
  draw_dust(state);
  face_sort(state);
  if (ldr_ws(game_state) == 0)
    draw_title(state);
  draw_faces(state);
  if (ldr_ws(game_state) == 1)
    draw_hud(state);
  else if (ldr_ws(game_state) == 0)
    title_screen(state);
  else if (FULL)
  {
    high_score_screen(state);
    name_entry(state);
  }
  return section_FRAME_END;
}

/**
 * $189A0: The high-score table during name entry (full game)
 *
 * The high-score picture and the table's three rows, then view_y rises
 * by 2 a frame to -&300 and, every other frame, view_z_rate steps by 1
 * towards pulling the camera to view_z &900.
 */
static void high_score_screen(magstate_t *state)
{
  u32 r5_texts; /* level_line (was r5) */
  u32 r9;       /* screen address (was r9) */
  s32 r0_view;  /* view_y or view_z (was r0) */
  s32 r1_rate;  /* view_z_rate (was r1) */

  rect_copy_masked(state, ldr_ws(screen) + 0x2368, WS + ws_hiscore_picture);
  r5_texts = WS + ws_level_line;
  r9 = text_plot(state, ldr_ws(screen) + 0x5A50, r5_texts + 0x120);
  r9 = text_plot(state, r9 + 0x1948, r5_texts + 0x140);
  text_plot(state, r9 + 0x1948, r5_texts + 0x160);

  r0_view = (s32) ldr_ws(view_y);
  if (r0_view < -0x300)
    str_ws(view_y, (u32) (r0_view + 2));
  r0_view = (s32) ldr_ws(view_z);
  r1_rate = (s32) ldr_ws(view_z_rate);
  if (r0_view < 0x900)
    r1_rate++;
  else if (r0_view > 0x900)
    r1_rate--;
  if (ldr_ws(display_bank) == 0)
    str_ws(view_z_rate, (u32) r1_rate);
}

/**
 * $16874: High-score name entry ($18A24 in the full game)
 *
 * In the demo nothing branches here and nothing sets game_state 2, the
 * state this code is for, or name_buffer. It is left from an unfinished
 * feature. The full game runs it each frame in game_state 2, after
 * high_score_screen.
 *
 * While the music fades to volume_target, the name is left alone.
 * Otherwise one key is read from the keyboard buffer (OS_Byte &91) and
 * edits the name, which has a "<" cursor after it:
 *
 * - Return, when the name is not empty, puts a space over the cursor and
 *   fades the music out.
 * - Delete rubs out the last character.
 * - A letter (lower case made upper case) or a space is added, up to 9.
 *
 * Once the music is silent, it fades back in from the start of the tune
 * and the game goes back to the title (game_state 0).
 *
 * Conv: the original sets sp to ws.dsym_stack for the player's calls.
 *
 * \return The next section: frame_end.
 */
static section_t name_entry(magstate_t *state)
{
  u32 r4_name; /* (was r4) */
  u32 r5_pos;  /* characters in the name (was r5) */
  u32 r2_key;  /* key read (was r2) */

  if ((s32) ldr_ws(volume) <= (s32) ldr_ws(volume_target))
  {
    r4_name = ldr_ws(name_buffer);
    r5_pos  = ldr_ws(name_pos);
    if (!os_byte_read_buffer(state, 0, &r2_key))
    {
      if (r2_key == 0x0D) /* Return */
      {
        if (r5_pos != 0)
        {
          str_ws(volume_target, 0);
          strb(state, r4_name + r5_pos, ' ');
        }
      }
      else if (r2_key == 0x7F) /* Delete */
      {
        if ((s32) r5_pos > 0)
        {
          strb(state, r4_name + r5_pos, ' ');
          r5_pos--;
          str_ws(name_pos, r5_pos);
          strb(state, r4_name + r5_pos, '<');
        }
      }
      else
      {
        if ((s32) r2_key > 'Z')
          r2_key -= 0x20;
        if (r2_key == ' ' || ((s32) r2_key >= 'A' && (s32) r2_key <= 'Z'))
        {
          if ((s32) r5_pos < 9)
          {
            strb(state, r4_name + r5_pos, r2_key);
            r5_pos++;
            str_ws(name_pos, r5_pos);
            strb(state, r4_name + r5_pos, '<');
          }
        }
      }
    }
  }

  if (ldr_ws(volume) != 0)
    return section_FRAME_END;
  str_ws(volume_target, 0x40);
  dsym_call(state, DSym_FlushOutput, 0, 0, 0);
  /* Conv: the original passes whatever r2 holds as the "once" flag: never
   * -1, so the tune repeats. The port passes 0. */
  dsym_call(state, DSym_PlaySingle, 0, 0xFF, 0);
  str_ws(game_state, 0);
  return section_FRAME_END;
}

/**
 * $16964: End of the frame
 *
 * Shows the bank just drawn and moves the drawing address to the other
 * bank. Waits for the vertical sync, and for one more if less than 3 cs
 * have passed since the last frame, so the game runs at no more than 25
 * frames a second. Then resets the timer and tests Escape: on the title
 * screen it quits, in a game it kills the ship.
 *
 * \return The next section: main_loop or quit.
 */
static section_t frame_end(magstate_t *state)
{
  u32 r1;         /* OS_Byte argument (was r1) */
  u32 r2;         /* OS_Byte argument (was r2) */
  u32 r0_bank;    /* bank to draw in next (was r0) */
  s32 r2_elapsed; /* centiseconds since the last frame (was r2) */
  u32 r0_state;   /* game state (was r4, then r0) */
  u32 r8_ship;    /* ship object (was r8) */

  r1 = ldr_ws(display_bank);
  os_byte(state, 0x71, &r1, &r2);
  r0_bank = ldr_ws(display_bank) ^ 1;
  str_ws(display_bank, r0_bank);
  if (r0_bank == 0)
    str_ws(screen, ldr_ws(screen) + BANK_SIZE);
  else
    str_ws(screen, ldr_ws(screen) - BANK_SIZE);

  os_byte(state, 0x13, &r1, &r2);
  os_word(state, 3, WS + ws_scratch);
  r2_elapsed = (s32) ldr_ws(scratch);
  if (r2_elapsed < 3)
    os_byte(state, 0x13, &r1, &r2);
  r0_state = ldr_ws(game_state);
  if (r0_state == 2)
  {
    if (r2_elapsed < 5)
      os_byte(state, 0x13, &r1, &r2);
  }
  str_ws(scratch, 0);
  str_ws(scratch + 4, 0);
  os_word(state, 4, WS + ws_scratch);

  /* Escape. */
  r1 = 0xFFFFFF8Fu; /* INKEY -113 */
  r2 = 0xFF;
  os_byte(state, 0x81, &r1, &r2);
  if (r1 != 0xFF)
    return section_MAIN_LOOP;
  r0_state = ldr_ws(game_state);
  if (r0_state == 0)
    return section_QUIT;
  if (r0_state == 2)
    return section_MAIN_LOOP;

  /* Escape in a game: no lives and no shield, so the ship dies. */
  str_ws(lives, 0);
  r8_ship = ldr_ws(objects);
  str(state, r8_ship + obj_SHIELD, 0xFFFFFFFFu);
  return section_MAIN_LOOP;
}

/**
 * $16A2C: Quit
 *
 * Stops the player, restores Escape (OS_Byte &C8) and returns to the
 * caller.
 */
static void quit(magstate_t *state)
{
  u32 r1; /* (was r1) */
  u32 r2; /* (was r2) */

  dsym_final(state);
  r1 = 0;
  r2 = 0;
  os_byte(state, 0xC8, &r1, &r2);
  /* Conv: the original reloads sp and lr from ws.saved_sp and returns. */
}

/* ----------------------------------------------------------------------- */

/**
 * $17554: Probe for the joystick interface at &33A0000
 *
 * Writes and reads back the interface's registers. Stores the result in
 * the literal at &176D4, which joystick_read loads: &80 for no interface,
 * &FF for no joystick, 0 for a joystick.
 *
 * Conv: the original enters SVC mode with OS_EnterOS to reach the
 * hardware and leaves it with TEQP. See joystick_io_read.
 */
static void joystick_probe(magstate_t *state)
{
  const u32 r10 = JOYSTICK_BASE; /* (was r10) */
  u32       r0;                  /* (was r0) */
  u32       r1;                  /* (was r1) */
  u32       r2;                  /* (was r2) */
  u32       r3;                  /* (was r3) */
  u32       r5;                  /* (was r5) */
  u32       r6;                  /* (was r6) */
  int       r8_tries;            /* tries left (was r8) */
  u32       r9_result;           /* result of the tries (was r9) */
  int       r0_attempts;         /* attempts left (was r0) */
  int       r1_reads;            /* steady reads still needed (was r1) */
  int       steady;              /* the inputs held still */

  joystick_io_write(state, r10, 0xF8);
  joystick_io_write(state, r10 + 4, 0x7F);
  r1 = joystick_io_read(state, r10);
  if (r1 & 0xED)
    goto L_17600;
  joystick_io_write(state, r10 + 4, 0x7F);
  r2 = joystick_io_read(state, r10 + 4);
  if (r2 & 0xDB)
    goto L_17600;
  joystick_io_write(state, r10 + 0xC, 0);
  r0 = joystick_io_read(state, r10);
  r1 = joystick_io_read(state, r10 + 4);
  if (r0 != r1)
    goto L_175F8;
  r1 = joystick_io_read(state, r10 + 8);
  if (r0 != r1)
    goto L_175F8;
  r1 = joystick_io_read(state, r10 + 0xC);
  if (r0 != r1)
    goto L_175F8;
  if (r0 != 0)
    goto L_17600;

  /* Write &82 and &E5 and wait; if the registers do not read back as
   * expected, there is no interface (&80). */
  joystick_io_write(state, r10, 0x82);
  joystick_io_write(state, r10 + 4, 0xE5);
  /* Conv: the delay loop (&1000 counts) is left out. It leaves r0 = 0. */
  r0 = 0;
  r1 = joystick_io_read(state, r10);
  if (r1 & 0xED)
    goto L_175F8;
  r2 = joystick_io_read(state, r10 + 4);
  (void) r2;
  /* Conv: bug preserved: the original tests r0 (0 after the delay loop)
   * where it means r2, so this branch is always taken. */
  if ((r0 & 0xDB) == 0)
    goto L_17600;

L_175F8:
  r0 = 0x80;
  goto L_176C4;

  /* Any opposing directions both set (left and right, up and down) means
   * no joystick (&FF). Conv: the original reads these as words; only the
   * low byte matters. */
L_17600:
  if ((joystick_io_read(state, r10 + 4) & 0x0C) == 0x0C ||
      (joystick_io_read(state, r10 + 4) & 0x03) == 0x03 ||
      (joystick_io_read(state, r10 + 8) & 0xC0) == 0xC0 ||
      (joystick_io_read(state, r10 + 8) & 0x28) == 0x28)
  {
    r0 = 0xFF;
    goto L_176C4;
  }

  /* Ten tries: the inputs must hold still for &1000 reads within &1E
   * attempts; a steady reading means a joystick (0), else &FF. */
  r8_tries  = 10;
  r9_result = 0xFF;
  do
  {
    steady      = 0;
    r0_attempts = 0x1E;
    do
    {
      r1_reads = 0x1000;
      r2       = joystick_io_read(state, r10 + 4) & 0x0F;
      r5       = joystick_io_read(state, r10 + 8) & 0xE8;
      do
      {
        r3 = joystick_io_read(state, r10 + 4) & 0x0F;
        r6 = joystick_io_read(state, r10 + 8) & 0xE8;
        if (r3 != r2 || r5 != r6)
          break;
      }
      while (--r1_reads);
      if (r1_reads == 0)
        steady = 1;
    }
    while (!steady && --r0_attempts);

    if (steady)
    {
      /* r0 = 0: a joystick. Stop after this try. */
      r9_result = 0;
      r8_tries  = 1;
    }
  }
  while (--r8_tries);
  r0 = r9_result;

  /* Store the result in the literal. */
L_176C4:
  strb(state, state->layout->joystick_flag, (u8) r0);
}

/**
 * $176D8: Read the &33A0000 joystick
 *
 * 
eturn 0 if joystick_probe found no joystick (a non-zero result byte),
 *         else the bits: 8 right, 4 left, 1 up, 2 down, &10 fire.
 */
static u32 joystick_read(magstate_t *state)
{
  if (ldrb(state, state->layout->joystick_flag) != 0)
    return 0;
  /* The original enters SVC mode (OS_EnterOS) to read the port and goes
   * back to USR mode (TEQP pc, #0). */
  return joystick_io_read(state, JOYSTICK_BASE + 4) & 0x1F;
}

/* ----------------------------------------------------------------------- */

void magnetoids_run(magstate_t *state)
{
  section_t section;

  start(state);

  section = section_MAIN_LOOP;
  for (;;)
  {
    switch (section)
    {
    case section_MAIN_LOOP:
      section = main_loop(state);
      break;
    case section_PLAY_STATE:
      section = play_state(state);
      break;
    case section_PLAYER_DEAD_CHECK:
      section = player_dead_check(state);
      break;
    case section_RESPAWN:
      section = respawn(state);
      break;
    case section_SPAWN_WAVE:
      section = spawn_wave(state);
      break;
    case section_CAMERA_UPDATE:
      section = camera_update(state);
      break;
    case section_PLAYER_INPUT:
      section = player_input(state);
      break;
    case section_FIRE:
      section = fire(state);
      break;
    case section_SPECIAL_LAUNCH:
      section = special_launch(state);
      break;
    case section_MOVE_OBJECTS:
      section = move_objects(state);
      break;
    case section_OBJECT_TURN:
      section = object_turn(state);
      break;
    case section_OBJECT_NORMALISE:
      section = object_normalise(state);
      break;
    case section_OBJECT_DEAD_CHECK:
      section = object_dead_check(state);
      break;
    case section_DEBRIS_GONE:
      section = debris_gone(state);
      break;
    case section_ROCK_SPLIT:
      section = rock_split(state);
      break;
    case section_ROCK_SPLIT_SMALL:
      section = rock_split_small(state);
      break;
    case section_ROCK_SPLIT_FOUR:
      section = rock_split_four(state);
      break;
    case section_MAKE_DEBRIS:
      section = make_debris(state);
      break;
    case section_MAKE_DROP:
      section = make_drop(state);
      break;
    case section_OBJECT_REMOVE:
      section = object_remove(state);
      break;
    case section_OBJECT_ALIVE:
      section = object_alive(state);
      break;
    case section_COLLIDE_ENEMIES:
      section = collide_enemies(state);
      break;
    case section_COLLIDE_ROCKS:
      section = collide_rocks(state);
      break;
    case section_STEER:
      section = steer(state);
      break;
    case section_OBJECT_DRAW:
      section = object_draw(state);
      break;
    case section_NEXT_OBJECT:
      section = next_object(state);
      break;
    case section_DRAW_SCENE:
      section = draw_scene(state);
      break;
    case section_NAME_ENTRY:
      section = name_entry(state);
      break;
    case section_FRAME_END:
      section = frame_end(state);
      break;
    case section_QUIT:
      quit(state);
      return;
    }
  }
}
