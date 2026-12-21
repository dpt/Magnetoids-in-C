/* Workspace.h -- workspace field offsets
 *
 * Generated from names.txt and full/names.txt by tools/ws2h.py.
 * Do not edit.
 *
 * Offsets are from the workspace base WS (r12 in the original). They
 * differ between the demo and the full game, so ws_NAME reads the
 * offset for the game that is loaded: it needs a state in scope.
 */

#ifndef MAGNETOIDS_WORKSPACE_H
#define MAGNETOIDS_WORKSPACE_H

#include "C99/Types.h"

/** The offset of a field that this game does not have. */
#define WS_NONE 0xFFFFFFFFu

typedef struct wsfields
{
  /* 4 bytes: sp on entry, for the exit */
  u32 saved_sp;
  /* 4 bytes: lr on entry, for the exit */
  u32 saved_lr;
  /* 16 bytes: parameter block for OS_Word and OS_ReadVduVariables; the leaf
     routines keep lr in its first word */
  u32 scratch;
  /* 4 bytes: the filled polygon's lowest row (after the corners in scratch and
     the 16 bytes beyond) */
  u32 poly_bottom;
  /* 4 bytes */
  u32 osword_block;
  /* 40 bytes: the face clipped to z >= &32: up to five (x, y) screen points,
     ends &80000000 */
  u32 clip_poly;
  /* 4 bytes: which list the move loop is walking: 0 enemies, 1 rocks, 2
     debris, 3 active */
  u32 move_list;
  /* 4 bytes: index into that list */
  u32 move_index;
  /* 4 bytes: palette flash index, stepped towards 0 each frame */
  u32 flash;
  /* 4 bytes: byte offset of the newest entry in cam_ring (step &48) */
  u32 cam_ring_pos;
  /* 4 bytes: 0 = title, 1 = playing, 2 = name entry (never set) */
  u32 game_state;
  /* 4 bytes: 0 mouse, 1 Joystick_Read, 2 &33A0000 joystick, 3 keys ' / X Z, 4
     keys S X . , */
  u32 control;
  /* 4 bytes: 8..&40; also the mouse speed (OS_Word &15,2) */
  u32 turn_speed;
  /* 4 bytes: rates *= inertia/256 each frame; &C0..&100 */
  u32 inertia;
  /* 4 bytes: 0 or 1: which ship; ship 1 rolls instead of yaws */
  u32 ship;
  /* 4 bytes: ship-change animation on the title screen */
  u32 ship_anim;
  /* 4 bytes: row of the variations menu, 0..3 */
  u32 menu_row;
  /* 4 bytes: 4 negated INKEY numbers: pitch +, pitch -, yaw +, yaw - */
  u32 turn_keys;
  /* 4 bytes: turn_keys for control 1..3: ' / X Z */
  u32 turn_keys_3;
  /* 4 bytes: turn_keys for control 4: S X . , */
  u32 turn_keys_4;
  /* 4 bytes: joystick fire button state */
  u32 joy_fire;
  /* 4 bytes: INKEY number: Select, or Space */
  u32 thrust_key;
  /* 4 bytes: INKEY number: Adjust, Return or A; also starts the game */
  u32 fire_key;
  /* 4 bytes: INKEY number: Menu, Shift or / */
  u32 special_key;
  /* 4 bytes: title screen page: 0 credits, 1 high scores, 2 variations menu;
     Space picks 2; cleared at respawn */
  u32 title_page;
  /* 4 bytes: high-score name entry: characters in the name, where the "<"
     cursor is; 0..9 */
  u32 name_pos;
  /* 4 bytes: -1 at the start of a game; +1 when the rock lists are empty */
  u32 level;
  /* 4 bytes: next entry of the level's spawn list, 0..16 */
  u32 wave_pos;
  /* 4 bytes: frames to the next spawn (&3C between spawns) */
  u32 spawn_timer;
  /* 4 bytes: message to show: 0 = level number, 4 = game over */
  u32 message;
  /* 4 bytes: frames left to show the message */
  u32 message_time;
  /* 4 bytes: adds +&3C (points) of each object destroyed in play */
  u32 score;
  /* 4 bytes: 2 at the start; < 0 ends the game */
  u32 lives;
  /* 4 bytes: delay before the next level or the respawn; reset to &50 */
  u32 countdown;
  /* 4 bytes: debris pieces made since the start of the level; at most &46 */
  u32 debris_count;
  /* 4 bytes: pointer to the visible-face list (8 bytes an entry) */
  u32 face_list;
  /* 4 bytes: bank shown (OS_Byte &71); the game draws in the other */
  u32 display_bank;
  /* 4 bytes: screen base address (OS_ReadVduVariables &95) */
  u32 screen;
  /* 4 bytes: OS_ReadDynamicArea 2 */
  u32 screen_size;
  /* 4 bytes: 1 = fast CPU (ARM3), 0 = ARM2; timed at start-up */
  u32 is_arm3;
  /* 4 bytes: random number state */
  u32 rng;
  /* 4 bytes: feedback value for the random number generator */
  u32 rng_taps;
  /* 4 bytes: the face's two-pixel colour, repeated in both halfwords */
  u32 face_colour;
  /* 4 bytes: launches left of object 6 (copy of the ship) */
  u32 specials;
  /* 4 bytes: object index the special is locked on; 0 = none */
  u32 target;
  /* 4 bytes: the target's projected screen x, from its first vertex */
  u32 target_x;
  /* 4 bytes: and y; the lock test (14A90) uses this point */
  u32 target_y;
  /* 1 bytes: power-up &E collected: the drone (object 7) flies with the ship */
  u32 got_drone;
  /* 1 bytes: power-up &C collected: thrust exponent &A in place of &C */
  u32 got_thrust;
  /* 1 bytes: power-up &A collected: reload period halved */
  u32 got_rapid;
  /* 1 bytes: power-up &D collected: +4 specials (at most 6) when the message
     ends */
  u32 got_specials;
  /* 1 bytes: power-up &B collected: +1 life when the message ends */
  u32 got_life;
  /* 4 bytes: set to &384 (900 frames) with got_thrust; nothing reads it */
  u32 thrust_time;
  /* 4 bytes: set to &384 with got_rapid; nothing reads it */
  u32 rapid_time;
  /* 4 bytes: added to y of each point in camera space */
  u32 view_y;
  /* 4 bytes: added to z of each point in camera space: the camera distance;
     -100 at start */
  u32 view_z;
  /* 4 bytes: view_z returns to this, 4 a frame, when view_z_rate is 0 */
  u32 view_z_rest;
  /* 4 bytes: Cursor Up and Down change it; damped by &F0/256 each frame */
  u32 view_z_rate;
  /* 1 bytes: current music volume */
  u32 volume;
  /* 1 bytes */
  u32 volume_2;
  /* 4 bytes: target music volume; 0 when a joystick button is pressed */
  u32 volume_target;
  /* 4 bytes: high-score name entry: address of the name; nothing sets it */
  u32 name_buffer;
  /* Demo only. 4 bytes: frames of play left in this demo: &640 + 0..&3FF at
     the start; at -1 the game ends */
  u32 demo_time;
  /* 36 bytes: 3x3 view matrix, integers scaled by 2^15: the ship's matrix 2-3
     frames ago */
  u32 camera;
  /* 24 bytes: object position - ship position (3 floats) */
  u32 rel_pos;
  /* 8 bytes: x^2 + y^2 + z^2 of rel_pos, float; 1.0 for ships */
  u32 dist2;
  /* 24 bytes: target position - special position (3 floats) */
  u32 target_rel;
  /* 32 bytes: transform block for the menu's ship picture (ship type 0) */
  u32 ship_model_a;
  /* 32 bytes: transform block for ship type 1 */
  u32 ship_model_b;
  /* 32 bytes: transform block: the title screen's spinning model */
  u32 title_model;
  /* 4 bytes: table of colour words for the screen clear */
  u32 flash_colours;
  /* 120 bytes: object pointers, relocated at start-up, ending &80000000; [0] =
     player ship */
  u32 objects;
  /* 80 bytes: object pointers ending &80000000: the active objects that are
     not rocks; room for 19 and the end marker */
  u32 enemies;
  /* 96 bytes: object pointers ending &80000000: the active rocks (types
     &10-&1F); empty = level clear; room for 23 and the end marker */
  u32 rocks;
  /* 284 bytes: list of type &2x objects (fragments), ends &80000000; room for
     70 and the end marker */
  u32 debris;
  /* 4 bytes: object pointers ending &80000000: the objects in play, [0] =
     ship; 8 words up to cam_ring */
  u32 active;
  /* 4 bytes: the word after the active list's first entry; &80000000 ends the
     list at play start */
  u32 active_end;
  /* 216 bytes: the ship's last 2 (ARM2) or 3 (ARM3) matrices, &48 bytes each */
  u32 cam_ring;
  /* 192 bytes: 64 bytes a level, entries 1-16 (word 0 unused): byte 0 = object
     type (&FF none), byte 2 = +&1F. The code allows 20 levels, but the demo
     holds only levels 1-3: its time limit ends play before level 4, whose
     entries would come from sprite_offsets and shades */
  u32 spawn_table;
  /* 40 bytes: offsets of the star sprites in sprite_data, by sprite number */
  u32 sprite_offsets;
  /* 1344 bytes: 28 colours: each 24 halfwords (two pixels), darkest to
     lightest */
  u32 shades;
  /* Demo only. 2752 bytes: nothing reads it; the same bytes in the full game */
  u32 unused_1230;
  /* 4 bytes: face_list points here */
  u32 face_store;
  /* 1600 bytes: 100 background sprites: x, y, z (ints) and a sprite number;
     ends &80000000 */
  u32 stars;
  /* 16 bytes: four &80000000 here cut a list short on an ARM2 */
  u32 detail_a;
  /* 1600 bytes: the stars in camera space, same layout */
  u32 star_view;
  /* 16 bytes: four &80000000 here cut a list short on an ARM2 */
  u32 detail_b;
  /* 600 bytes: 50 dust points (x, y, z ints) round the ship */
  u32 dust;
  /* 600 bytes: the dust in camera space */
  u32 dust_view;
  /* 2048 bytes: the music player's sp (full descending, so its stack lies
     below); above it, the polygon edge table: 256 rows of two words (one x per
     side) */
  u32 dsym_stack;
  /* 12 bytes: the score in decimal, made by OS_BinaryToDecimal over eight
     spaces */
  u32 score_text;
  /* 16 bytes: "LEVEL" line, 32 bytes; the number goes at +&10 (level_text) */
  u32 level_line;
  /* 16 bytes: the level number (1-based) in decimal, up to 3 digits,
     &FF-filled */
  u32 level_text;
  /* 128 bytes: 32-byte &FF-terminated lines: HIGHSCORES, MAGNETOID
     APPROACHING, SHIP DESTROYED, GAME OVER */
  u32 title_texts;
  /* 384 bytes: credits and the high-score table, 32-byte lines */
  u32 credits_text;
  /* 32 bytes: "switching to ARM2 mode ..." (0-terminated) */
  u32 arm2_text;
  /* 32 bytes: "switching to ARM3 mode ..." (0-terminated) */
  u32 arm3_text;
  /* 192 bytes: control names: ACORN, RTFM, SERIAL PORT, SET A, SET B, blank */
  u32 control_texts;
  /* Demo only. 13 bytes: "DEMO VERSION", &FF-terminated, drawn in the attract
     mode */
  u32 demo_text;
  /* 96 bytes: MOID GUN AHEAD, WATCH OUT !, SNIPER APPROACHING */
  u32 warning_texts;
  /* 288 bytes: variations menu lines, then HEY! DID YOU CHEAT?, CONGRATS
     COMMANDER !, ship names */
  u32 menu_texts;
  /* 1700 bytes: star sprites: per row a start byte and a length (0 ends), then
     pixels */
  u32 sprite_data;
  /* 1200 bytes: three run-length title pictures, &132 bytes apart (rle_plot) */
  u32 title_rle;
  /* 5040 bytes: 45 characters, '0' to '\', &70 bytes each: 7 rows x (data0,
     mask0, data1, mask1) */
  u32 font;
  /* 2880 bytes: ten 12x12 digit sprites (data and mask, &120 bytes each), for
     the score */
  u32 digit_sprites;
  /* 1296 bytes: 12-pixel HUD icons (&90 bytes each): specials, lamps lit and
     unlit */
  u32 lamp_sprites;
  /* 288 bytes: the life icon for ship type 0 */
  u32 life_sprite_a;
  /* 144 bytes: the life icon for ship type 1 */
  u32 life_sprite_b;
  /* 4608 bytes: 12x12 masked icons (&120 bytes each) for the radar list, by
     the object's +&1A */
  u32 icon_sprites;
  /* 8104 bytes: masked title picture (rect_copy_masked) */
  u32 title_logo;
  /* 3688 bytes: title picture (rect_copy) */
  u32 title_band;
  /* 5896 bytes: masked title picture (rect_copy_masked) */
  u32 title_ship;
  /* 4416 bytes: HUD picture at x &54 of row 0 */
  u32 hud_top;
  /* 1268 bytes: HUD picture (rect_copy format) at the screen's top left */
  u32 hud_top_left;
  /* 236 bytes: HUD picture at row &1A, x &28 (fifth row group) */
  u32 hud_left;
  /* 548 bytes: HUD picture at x &134 of row 0 */
  u32 hud_top_right;
  /* 264 bytes: HUD picture at row &29, x &34 */
  u32 hud_bottom;
  /* 1736 bytes: masked HUD picture at row &1D, x &20 */
  u32 hud_gauge_l;
  /* 1520 bytes: masked HUD picture at row &1D, x &80 */
  u32 hud_gauge_r;
  /* 2600 bytes: picture for message 4 (game over) */
  u32 game_over_picture;
  /* 1448 bytes: "LEVEL" picture shown with a level's message (masked, 60 x 12)
     */
  u32 level_picture;
  /* 520 bytes: menu picture for control 1 (Acorn joystick) */
  u32 acorn_picture;
  /* 520 bytes: menu picture for control 2 (RTFM joystick) */
  u32 rtfm_picture;
  /* 1032 bytes: menu picture for controls 3 and 4 (keyboard sets A and B) */
  u32 keys_picture;
  /* 520 bytes: menu picture for control 0 (the mouse) */
  u32 mouse_picture;
  /* 34 bytes: "0" to "F", each &FF-terminated (2 bytes), for the menu's
     numbers */
  u32 hex_digits;
  /* 52 bytes: instrument words for DSym_PlayInstrPacked, one per sound effect
     */
  u32 sounds;
  /* Demo only. 268 bytes: nothing reads it: zeros, a few bytes and two 8 x 8
     byte patterns */
  u32 unused_12650;
  /* 32772 bytes: sin(i x pi/8192) as packed floats, i = 0..&2000 */
  u32 sin_table;
  /* 16388 bytes: asin(i/4096) as an angle, &1000 = pi/2, i = 0..&1000 */
  u32 asin_table;
  /* 65536 bytes: 1/i as packed floats; entry 0 is &FFFF */
  u32 recip_table;
  /* 32768 bytes: sqrt(2i) as packed floats, i = 0..&1FFF; it ends 4 bytes
     before the music player */
  u32 sqrt_table;
  /* 31640 bytes: 70 debris records of &1C4 bytes; +&19 = 0 marks a free one */
  u32 debris_pool;
  /* Full game only. 4 bytes: the high-score table's scores, best first: 25000,
     10000, 5000 */
  u32 hiscore_1;
  /* Full game only. 4 bytes */
  u32 hiscore_2;
  /* Full game only. 4 bytes */
  u32 hiscore_3;
  /* Full game only. 4 bytes: 1 when the cheat has been typed: Page Up and Page
     Down change the level */
  u32 cheat;
  /* Full game only. 4 bytes: letters of cheat_keys typed so far; &14 after a
     wrong key (no more tries) */
  u32 cheat_pos;
  /* Full game only. 2752 bytes: nothing reads it; the same bytes as the demo's
     unused_1230 */
  u32 unused_166C;
  /* Full game only. 2792 bytes: picture over the high-score table during name
     entry (masked, 116 x 12) */
  u32 hiscore_picture;
  /* Full game only. 17 bytes: the cheat, as internal key numbers + 1: "GORT
     THE LEADCOAT" */
  u32 cheat_keys;
  /* Full game only. 832 bytes: nothing reads it: the demo's unused_12650 (its
     last 56 bytes cleared), then &234 more zeros */
  u32 unused_13574;
}
wsfields_t;

extern const wsfields_t ws_demo_fields;
extern const wsfields_t ws_full_fields;

#define ws_saved_sp              (state->layout->fields->saved_sp)
#define ws_saved_lr              (state->layout->fields->saved_lr)
#define ws_scratch               (state->layout->fields->scratch)
#define ws_poly_bottom           (state->layout->fields->poly_bottom)
#define ws_osword_block          (state->layout->fields->osword_block)
#define ws_clip_poly             (state->layout->fields->clip_poly)
#define ws_move_list             (state->layout->fields->move_list)
#define ws_move_index            (state->layout->fields->move_index)
#define ws_flash                 (state->layout->fields->flash)
#define ws_cam_ring_pos          (state->layout->fields->cam_ring_pos)
#define ws_game_state            (state->layout->fields->game_state)
#define ws_control               (state->layout->fields->control)
#define ws_turn_speed            (state->layout->fields->turn_speed)
#define ws_inertia               (state->layout->fields->inertia)
#define ws_ship                  (state->layout->fields->ship)
#define ws_ship_anim             (state->layout->fields->ship_anim)
#define ws_menu_row              (state->layout->fields->menu_row)
#define ws_turn_keys             (state->layout->fields->turn_keys)
#define ws_turn_keys_3           (state->layout->fields->turn_keys_3)
#define ws_turn_keys_4           (state->layout->fields->turn_keys_4)
#define ws_joy_fire              (state->layout->fields->joy_fire)
#define ws_thrust_key            (state->layout->fields->thrust_key)
#define ws_fire_key              (state->layout->fields->fire_key)
#define ws_special_key           (state->layout->fields->special_key)
#define ws_title_page            (state->layout->fields->title_page)
#define ws_name_pos              (state->layout->fields->name_pos)
#define ws_level                 (state->layout->fields->level)
#define ws_wave_pos              (state->layout->fields->wave_pos)
#define ws_spawn_timer           (state->layout->fields->spawn_timer)
#define ws_message               (state->layout->fields->message)
#define ws_message_time          (state->layout->fields->message_time)
#define ws_score                 (state->layout->fields->score)
#define ws_lives                 (state->layout->fields->lives)
#define ws_countdown             (state->layout->fields->countdown)
#define ws_debris_count          (state->layout->fields->debris_count)
#define ws_face_list             (state->layout->fields->face_list)
#define ws_display_bank          (state->layout->fields->display_bank)
#define ws_screen                (state->layout->fields->screen)
#define ws_screen_size           (state->layout->fields->screen_size)
#define ws_is_arm3               (state->layout->fields->is_arm3)
#define ws_rng                   (state->layout->fields->rng)
#define ws_rng_taps              (state->layout->fields->rng_taps)
#define ws_face_colour           (state->layout->fields->face_colour)
#define ws_specials              (state->layout->fields->specials)
#define ws_target                (state->layout->fields->target)
#define ws_target_x              (state->layout->fields->target_x)
#define ws_target_y              (state->layout->fields->target_y)
#define ws_got_drone             (state->layout->fields->got_drone)
#define ws_got_thrust            (state->layout->fields->got_thrust)
#define ws_got_rapid             (state->layout->fields->got_rapid)
#define ws_got_specials          (state->layout->fields->got_specials)
#define ws_got_life              (state->layout->fields->got_life)
#define ws_thrust_time           (state->layout->fields->thrust_time)
#define ws_rapid_time            (state->layout->fields->rapid_time)
#define ws_view_y                (state->layout->fields->view_y)
#define ws_view_z                (state->layout->fields->view_z)
#define ws_view_z_rest           (state->layout->fields->view_z_rest)
#define ws_view_z_rate           (state->layout->fields->view_z_rate)
#define ws_volume                (state->layout->fields->volume)
#define ws_volume_2              (state->layout->fields->volume_2)
#define ws_volume_target         (state->layout->fields->volume_target)
#define ws_name_buffer           (state->layout->fields->name_buffer)
#define ws_demo_time             (state->layout->fields->demo_time)
#define ws_camera                (state->layout->fields->camera)
#define ws_rel_pos               (state->layout->fields->rel_pos)
#define ws_dist2                 (state->layout->fields->dist2)
#define ws_target_rel            (state->layout->fields->target_rel)
#define ws_ship_model_a          (state->layout->fields->ship_model_a)
#define ws_ship_model_b          (state->layout->fields->ship_model_b)
#define ws_title_model           (state->layout->fields->title_model)
#define ws_flash_colours         (state->layout->fields->flash_colours)
#define ws_objects               (state->layout->fields->objects)
#define ws_enemies               (state->layout->fields->enemies)
#define ws_rocks                 (state->layout->fields->rocks)
#define ws_debris                (state->layout->fields->debris)
#define ws_active                (state->layout->fields->active)
#define ws_active_end            (state->layout->fields->active_end)
#define ws_cam_ring              (state->layout->fields->cam_ring)
#define ws_spawn_table           (state->layout->fields->spawn_table)
#define ws_sprite_offsets        (state->layout->fields->sprite_offsets)
#define ws_shades                (state->layout->fields->shades)
#define ws_unused_1230           (state->layout->fields->unused_1230)
#define ws_face_store            (state->layout->fields->face_store)
#define ws_stars                 (state->layout->fields->stars)
#define ws_detail_a              (state->layout->fields->detail_a)
#define ws_star_view             (state->layout->fields->star_view)
#define ws_detail_b              (state->layout->fields->detail_b)
#define ws_dust                  (state->layout->fields->dust)
#define ws_dust_view             (state->layout->fields->dust_view)
#define ws_dsym_stack            (state->layout->fields->dsym_stack)
#define ws_score_text            (state->layout->fields->score_text)
#define ws_level_line            (state->layout->fields->level_line)
#define ws_level_text            (state->layout->fields->level_text)
#define ws_title_texts           (state->layout->fields->title_texts)
#define ws_credits_text          (state->layout->fields->credits_text)
#define ws_arm2_text             (state->layout->fields->arm2_text)
#define ws_arm3_text             (state->layout->fields->arm3_text)
#define ws_control_texts         (state->layout->fields->control_texts)
#define ws_demo_text             (state->layout->fields->demo_text)
#define ws_warning_texts         (state->layout->fields->warning_texts)
#define ws_menu_texts            (state->layout->fields->menu_texts)
#define ws_sprite_data           (state->layout->fields->sprite_data)
#define ws_title_rle             (state->layout->fields->title_rle)
#define ws_font                  (state->layout->fields->font)
#define ws_digit_sprites         (state->layout->fields->digit_sprites)
#define ws_lamp_sprites          (state->layout->fields->lamp_sprites)
#define ws_life_sprite_a         (state->layout->fields->life_sprite_a)
#define ws_life_sprite_b         (state->layout->fields->life_sprite_b)
#define ws_icon_sprites          (state->layout->fields->icon_sprites)
#define ws_title_logo            (state->layout->fields->title_logo)
#define ws_title_band            (state->layout->fields->title_band)
#define ws_title_ship            (state->layout->fields->title_ship)
#define ws_hud_top               (state->layout->fields->hud_top)
#define ws_hud_top_left          (state->layout->fields->hud_top_left)
#define ws_hud_left              (state->layout->fields->hud_left)
#define ws_hud_top_right         (state->layout->fields->hud_top_right)
#define ws_hud_bottom            (state->layout->fields->hud_bottom)
#define ws_hud_gauge_l           (state->layout->fields->hud_gauge_l)
#define ws_hud_gauge_r           (state->layout->fields->hud_gauge_r)
#define ws_game_over_picture     (state->layout->fields->game_over_picture)
#define ws_level_picture         (state->layout->fields->level_picture)
#define ws_acorn_picture         (state->layout->fields->acorn_picture)
#define ws_rtfm_picture          (state->layout->fields->rtfm_picture)
#define ws_keys_picture          (state->layout->fields->keys_picture)
#define ws_mouse_picture         (state->layout->fields->mouse_picture)
#define ws_hex_digits            (state->layout->fields->hex_digits)
#define ws_sounds                (state->layout->fields->sounds)
#define ws_unused_12650          (state->layout->fields->unused_12650)
#define ws_sin_table             (state->layout->fields->sin_table)
#define ws_asin_table            (state->layout->fields->asin_table)
#define ws_recip_table           (state->layout->fields->recip_table)
#define ws_sqrt_table            (state->layout->fields->sqrt_table)
#define ws_debris_pool           (state->layout->fields->debris_pool)
#define ws_hiscore_1             (state->layout->fields->hiscore_1)
#define ws_hiscore_2             (state->layout->fields->hiscore_2)
#define ws_hiscore_3             (state->layout->fields->hiscore_3)
#define ws_cheat                 (state->layout->fields->cheat)
#define ws_cheat_pos             (state->layout->fields->cheat_pos)
#define ws_unused_166C           (state->layout->fields->unused_166C)
#define ws_hiscore_picture       (state->layout->fields->hiscore_picture)
#define ws_cheat_keys            (state->layout->fields->cheat_keys)
#define ws_unused_13574          (state->layout->fields->unused_13574)

#endif /* MAGNETOIDS_WORKSPACE_H */
