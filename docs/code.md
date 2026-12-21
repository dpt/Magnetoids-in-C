# The original code

How the demo starts, what its code does and how it calls RISC OS and
the music player. Addresses are the demo's; `full-game.md` gives the
full game's changes.

## How the program starts

1. `!Run` releases the memory of the system areas, then runs `LoadCode`.
2. `LoadCode` (at &8000) changes the screen mode with VDU 22 and hides the
   cursor. Then it sets the palette to black with VDU 19.
3. It finds the start of screen memory with OS_ReadDynamicArea 2 and loads
   `Logodump` there with OS_File.
4. It loads `Proggy` with OS_File 12 at &825C, which is the first address after
   `LoadCode`.
5. It fades the logo in and then out with VDU 19 palette changes.
6. It branches to &825C.

## Start-up

At &825C the program sets r12 to its workspace. It sets the screen mode with
VDU 22, sets the mouse pointer with OS_Word &15 and hides the cursor. It
finds the screen memory with OS_ReadVduVariables and OS_ReadDynamicArea.

Then it applies the relocation table at &179A8. Each entry is an offset. The
program adds the load address &825C to the word at that offset. The value
&80000000 ends the table. All of the entries point into the data at &7F42C
and after.

The program then finds the processor type. It shows "switching to ARM2 mode"
or "switching to ARM3 mode" and keeps the result at [r12,#&14C].

## The embedded music player

Proggy contains a complete RISC OS relocatable module:
"DSymphonyPlayer 1.00 (22 Feb 1993) © BASS 1991/92, Freeware". It plays music
in the Digital Symphony format. The header is at &49E70:

| Offset | Entry                         |
| ------ | ----------------------------- |
| +&39C  | Initialisation (&4A20C)       |
| +&428  | Finalisation (&4A298)         |
| +&344  | Service call handler (&4A1B4) |
| +&38   | Title string                  |
| +&48   | Help string                   |
| +&84   | Command table                 |
| —      | SWI chunk &45880              |
| +&438  | SWI handler (&4A2A8)          |
| +&4F4  | SWI name table                |

The game does not load the module into the RMA. It calls `sub_49E9C`, which
branches directly to the SWI handler with the SWI number in r11. The handler
uses a jump table of 29 entries at &4A2C0.

The player modifies its own code:

- Four unrolled mixing loops (at &4A68C, &4B398, &4BEDC and &4D268) each have
  208 steps. Each step has one zero word. The code at &51D20–&51D60 writes a
  `STRB r0,[r12],#n` instruction into each zero word. The value of n
  (&E4CC0000 + n) depends on the output buffer layout.
- The loop at &51D78 fills the four-word slots at &4A548 and &4A658.
- The tables at &52004–&52068 hold complete instructions (for example
  `MOV r0,r0` and `MOV r0,r0,LSR #1`). The code at &51DB8–&51E04 and &51FB4
  copies them into the mixing code to change the volume shift and the
  addressing.

The listing marks each such word as `PATCH SLOT` or `PATCHED`, and each code
word that is also read as data as `SELF-MODIFIED`.

### How the player works

The listing comments every instruction of the player. In outline:

- **Hooking in.** `DSym_Configure` (&51B6C) keeps the sound system's old
  configuration and stereo positions, then gives Sound_Configure the fill
  code at &4EBD4. `dsym_set_rate` (&51CB4) patches the code for the number
  of voices (1, 2, 4 or 8) and works out the tick timing. DSym_Final puts the
  old configuration back. `dsym_lock` and `dsym_unlock` stop the fill code
  from mixing while the player changes its state.
- **The clock.** The fill code times a number of buffers with
  OS_ReadMonotonicTime to find the VIDC clock (24 MHz, 25.175 MHz or 36 MHz).
  It then scales each voice's pitch step to suit. The pitch table at &5231C
  (1024 words, one per period) is built at run time, 32 entries a buffer.
- **The voices.** Each voice has a 32-byte record at &4FD60: the position
  (20.12 fixed point), the pitch step, the loop start, the end, the sample
  address, the attenuation and flags. The output buffer is interleaved: the
  patched `STRB r0,[r12],#voices` writes every n-th byte.
- **Mixing.** There are four unrolled loops of 208 steps: looped or not, at
  full volume or attenuated. The code enters a loop at a computed address. It
  finds how many steps are left before the sample's end by long division.
  Samples are 8-bit VIDC log values, so attenuation is a saturating subtract.
- **The sequencer.** Each buffer the fill code counts the tick. On a new row
  `dsym_song_tick` (&50460) reads one note word for each voice: bits 0-5 the
  note, 6-12 the instrument, 14-19 the effect and 20-31 its parameter.
  `dsym_start_notes` (&5114C) starts the notes and runs the first-tick
  effects; `dsym_effects_tick` (&5077C) runs the effects on later ticks.
  The effects are the Protracker set plus some of Digital Symphony's own
  (line jump, set stereo, an up-call to the program and others). The period
  table at &4EFEC is the Protracker table, 16 fine-tune rows of 37 periods.
- **Samples.** `dsym_convert_samples` (&5331C) changes the tune's
  delta-coded 8-bit samples to VIDC log form once, through the table at
  &5221C, less the attenuation for the present Sound_Volume.

The player has one fault. The pattern loop effect on later ticks (&50DD4)
stores its state with `STMIA r0,{r1,lr}` where r0 holds the loop count, not
the address at r12+&3C. It writes over the words at address 0 and 4, the
processor's vectors. The same effect on the first tick (&516BC) is correct.

## Routines with no references

These routines are complete but nothing in the binary calls them:

| Address       | What it seems to do                                                                                                                                   |
| ------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------- |
| &16874–&16964 | High-score name entry. Reads keys with OS_Byte &91 into a 9-character name and handles Return (&0D) and Delete (&7F). It sets game state 0 when done. |
| &4EBE8        | A timing routine with OS_ReadMonotonicTime. It ends with `B &4A5EC`.                                                                                  |

Nothing branches to &51AC8 either, but it is used: it lowers the VU levels of
voices 4 to 7. With eight voices `dsym_set_rate` patches the return at &51AC4
so that the code runs on into it.

## RISC OS calls

The program makes these SWI calls. The names come from Arculator's SWI table.

| SWI                                                       | Use                                                                                                 |
| --------------------------------------------------------- | --------------------------------------------------------------------------------------------------- |
| OS_Byte, OS_Word                                          | Read the keyboard and the mouse; set the screen bank and similar functions.                         |
| OS_WriteC, OS_WriteI (VDU 12, 16, 17, 19, 22), OS_Write0  | Set the screen mode and the palette; clear the screen; write text.                                  |
| OS_RemoveCursors                                          | Hide the text cursor.                                                                               |
| OS_ReadVduVariables, OS_ReadDynamicArea                   | Find the screen memory.                                                                             |
| OS_File                                                   | Load files.                                                                                         |
| OS_BinaryToDecimal                                        | Show the score.                                                                                     |
| OS_ReadMonotonicTime                                      | Timing.                                                                                             |
| OS_ReadUnsigned                                           | Read a number from a string.                                                                        |
| OS_EnterOS, OS_IntOff, OS_IntOn                           | Supervisor mode and interrupt control, probably to access the hardware directly.                    |
| Sound_Configure, Sound_Enable, Sound_Stereo, Sound_Volume | Set up the sound system. The music player is inside the program. It uses no separate player module. |
| Joystick_Read                                             | Acorn joystick controls.                                                                            |

## Game code

### Workspace

In the game code r12 always holds the workspace address, &17704. Fields are
read and written as `[r12,#offset]`. The listing names the fields that are
known (`ws.screen`, `ws.game_state` and so on); `names.txt` gives the list.

The floating-point code (below) is short of registers and uses r12 for an
exponent. It sets r12 again afterwards with `ADD r12,pc,#..` and
`ADD r12,r12,#..`. In the 3D update code at &DD5C–&E56C each of three blocks
does that, but a block is skipped when the x component of its vector is 0.
If all three are skipped, the reads of `ws.game_state` from &E594 use a wrong
r12. This may be a fault in the original game, or a case that cannot occur.
The listing marks the reads that can be reached this way.

### Floating point

The game has its own floating-point format. It does not use the FPA or FP
emulator. A number is two words, (m, e), with value m × 2^-e. m is a signed
mantissa, normalised so that &8000 ≤ |m| ≤ &FFFF. Zero is m = 0.

- Multiply: e = e1 + e2 − 15 and m = (m1 × m2) >> 15. A negative operand is
  negated first, because the shift is a logical shift. If bit 16 of the result
  is set, then m is shifted right once more and e is decreased by 1.
- Add with the same sign: shift the smaller operand right by the difference
  of the exponents, add, then normalise to the right if the result overflows.
- Add with different signs: align the same way, subtract, then shift left
  until bit 15 is set. A zero result stays 0.

The operations are written inline, not called. About 65% of the game code is
repeated byte-identical sequences, most of them these operations. The listing
marks each copy with `>>> NAME` and `<<< end of NAME` (see `macro` in
`names.txt`). A copy that uses other registers is marked as a variant.

| Macro  | Words | Copies | Operation                                    |
| ------ | ----- | ------ | -------------------------------------------- |
| FADD   | 36    | 144    | (r2,r3) := (r2,r3) + (r0,r1), then normalise |
| FMULSP | 17    | 111    | (r0,r1) := (r0,r1) × (sp,lr)                 |

### Joystick at &33A0000

`joystick_probe` (&17554) looks for a joystick interface at &33A0000, the
Econet slot address. It enters SVC mode and reads the registers at +0, +4, +8
and +&C. It stores the result byte in the word at &176D4: 0 means present.
`joystick_read` (&176D8) returns 0 if the interface is absent. Otherwise it
returns [&33A0004] AND &1F: bit 3 = right, bit 2 = left, bit 0 = up, bit 1 =
down, bit 4 = fire. The game uses it when `ws.control` is 2. It also reads
Acorn's joystick with Joystick_Read.

### Controls

The title screen has a variations menu (`options_menu`, &16484). Cursor Up
and Down choose a row; Cursor Left and Right change it:

| Row | Setting                                                                   |
| --- | ------------------------------------------------------------------------- |
| 0   | The ship (`ws.ship`, 0 or 1). Ship 1 rolls where ship 0 yaws.             |
| 1   | The control method (`ws.control`). It also sets the keys and the inertia. |
| 2   | The turn speed (`ws.turn_speed`, 8 to &40). It also sets the mouse speed. |
| 3   | The inertia (`ws.inertia`, &C0 to &100).                                  |

| Control                          | Turn               | Thrust | Fire             | Special |
| -------------------------------- | ------------------ | ------ | ---------------- | ------- |
| 0 Mouse                          | Mouse              | Select | Adjust           | Menu    |
| 1 Acorn joystick (Joystick_Read) | Stick              | Space  | Return or button | Shift   |
| 2 Joystick at &33A0000           | Stick              | Space  | Return or button | Shift   |
| 3 Keyboard                       | ' / pitch, X Z yaw | Space  | Return           | Shift   |
| 4 Keyboard                       | S X pitch, . , yaw | Space  | A                | /       |

The keys are kept as INKEY numbers (`ws.turn_keys`, `ws.thrust_key`,
`ws.fire_key`, `ws.special_key`) and tested with OS_Byte &81. The listing
names each constant key test, for example `INKEY -99: Space`. In the key
tables, -80 is taken to be the ' key: check this on a real keyboard.

`player_input` (&91C8) adds the input to the ship's turn rates: +&80 pitch,
+&88 yaw (+&84 roll for ship 1). Each rate is then multiplied by
`ws.inertia`/256 and kept below &600. The mouse sets the rates directly. The
Acorn joystick has a dead zone of ±&20.

The fire key also starts a game from the title screen. The special key
(`special_launch`, &9D74) launches object 6, a copy of the ship at its
position and speed, while `ws.specials` is above 0. During play Cursor Up
and Down move the camera nearer or further (`ws.view_z_rate`). F1 pauses the game until Space or Select is
pressed.

### Main loop

`main_loop` (&8444) runs once a frame. It steps `ws.flash` towards 0 and
clears the screen with the colour word from `ws.flash_colours`, with an
unrolled STM of 12 registers. It advances the random number generator
(`ws.rng`, a shift register with feedback `ws.rng_taps`). It moves the music
volume towards `ws.volume_target` and then acts on `ws.game_state`:

| State | Meaning                                                                                                                                     |
| ----- | ------------------------------------------------------------------------------------------------------------------------------------------- |
| 0     | Title and attract screens. Escape quits to the desktop.                                                                                     |
| 1     | Playing. Escape sets the lives to 0 and kills the ship.                                                                                     |
| 2     | High-score name entry. Nothing sets this state: the name-entry routine at &16874 is never called, and the checks for state 2 are dead code. |

In state 1 (`play_state`, &85C4), when the lists `ws.rocks` and `ws.enemies`
are empty and `ws.countdown` has run out, the next level starts. `ws.level`
goes up by 1 and is written as text with OS_BinaryToDecimal. The tune
plays song positions 26 to 32 once. Levels 2, 13, 15 and 17 choose other
positions; those for 13, 15 and 17 are past the end of the demo's song, so
those levels have no music.
`player_dead_check` (&8710) handles a ship that is not active: the music fades,
`ws.lives` goes down by 1 after the countdown, and below 0 the game ends.

`frame_end` (&16964) shows the bank just drawn with OS_Byte &71 and moves the
drawing address to the other bank (±&14000, the size of a mode 13 screen).
It waits for the vertical sync with OS_Byte &13. If less than 3 cs have
passed since the last frame (read with OS_Word 3), it waits for one more, so
the game runs at no more than 25 frames a second on a 50 Hz display. Then it
resets the timer with OS_Word 4 and tests Escape with INKEY -113.

The game calls the embedded music player through `dsym_call` (&49E9C) with
the SWI offset in r11. The listing names each call from the player's SWI
name table (`DSym_Vol`, `DSym_PlaySingle` and so on).

### Routines

| Address | Name              | What it does                                                                 |
| ------- | ----------------- | ---------------------------------------------------------------------------- |
| &825C   | start             | Start-up: screen mode, joystick probe, relocation, CPU test, music.          |
| &8444   | main_loop         | The frame loop.                                                              |
| &85C4   | play_state        | Game state 1: level change.                                                  |
| &8710   | player_dead_check | Lives and game over.                                                         |
| &91C8   | player_input      | Controls to turn rates; thrust, fire and special.                            |
| &9D74   | special_launch    | Launches object 6 from the ship.                                             |
| &16484  | options_menu      | The title screen variations menu.                                            |
| &16964  | frame_end         | Bank swap, frame timing and Escape.                                          |
| &16A2C  | quit              | Return to the desktop.                                                       |
| &49E9C  | dsym_call         | Calls the music player's SWI handler.                                        |
| &16A54  | text_plot         | Draws a string with a mask, from the font at ws+&65EC.                       |
| &16B70  | text_shadow       | Draws only the mask of a string: a silhouette.                               |
| &16C54  | block12_copy      | Copies a 12 × 12 block without a mask.                                       |
| &16CD4  | sprite12_nomask   | Draws a 12 × 12 masked-format sprite without its mask.                       |
| &16D6C  | sprite12_masked   | Draws a 12 × 12 sprite with its mask.                                        |
| &16F58  | clear_rect12      | Clears a rectangle 12 rows high.                                             |
| &17150  | object_transform  | Rotates and projects a 3D object; culls back faces and builds the face list. |
| &17448  | rle_plot          | Draws run-length data.                                                       |
| &17478  | rect_copy         | Copies a rectangle without a mask.                                           |
| &174D8  | rect_copy_masked  | Copies a rectangle with a mask.                                              |
| &17554  | joystick_probe    | Looks for the &33A0000 joystick.                                             |
| &176D8  | joystick_read     | Reads the &33A0000 joystick.                                                 |

In the drawing routines r9 is the screen address and sp is a source pointer,
not a stack. A row of mode 13 is &140 bytes.

The binary also contains the strings "switching to ARM2 mode" and "switching
to ARM3 mode". The program has different code paths for the ARM2 and the ARM3
(for example, the cache).
