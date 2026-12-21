# Magnetoids reverse engineering

This project reverse engineers the 1994 Acorn Archimedes demo of
**Magnetoids**, a 3D game in the style of Asteroids. The code and game design
are by Frank Föhl. The music is by Thomas "Avatar" Mohr and some of the
graphics are by David Flynn. Oregan Developments published it.

## Goals

1. **Teach.** The work is for teaching. All of the code is disassembled and
   the documentation must be accurate. It must explain what each routine does,
   how the data is laid out and how the program uses the RISC OS and the
   hardware.
2. **Port.** Use that documentation to make a portable version of the game in
   C99 with SDL3.

## Source material

The original application is `!MGNTOIDS`, from an Arculator hostfs directory
(`~/src/arculator/install/hostfs/!MGNTOIDS`). It contains these files:

| File        | Size    | What it is |
|-------------|---------|------------|
| `!Run`      | 187 B   | Obey file. Loads MemAlloc, sets the system areas (RMA, fonts, sprites, RAMFS and system) to zero, kills MemAlloc, asks for a 513K WimpSlot and runs `LoadCode`. |
| `!Help`     | 4 KB    | Instructions, controls and credits. |
| `!Sprites`  | 864 B   | Filer icon. |
| `MemAlloc`  | 2.6 KB  | Relocatable module (MemAlloc util 0.11, 6 Dec 1988). It gives the `*RMASize`, `*FontSize` and similar commands that `!Run` uses. |
| `LoadCode`  | 604 B   | Absolute loader, run at &8000. |
| `Logodump`  | 9.7 KB  | Title logo, loaded straight into screen memory. |
| `Proggy`    | 512 KB  | Game code and data, run at &825C. |

`proggy.bin` and `loadcode.bin` in this directory are unchanged copies of
`Proggy` and `LoadCode`.

The `!Help` file says that the demo is public domain. You can give it to
others only if all the files are present and unchanged. Do not change the
copies in this directory. The port must read the game's data from the
original files. It must not contain changed copies of them.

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

## Layout of Proggy

The traced disassembly (`proggy.s`) confirms these code ranges. The tracer
finds 89,924 bytes of code: 62,620 bytes of game code and 27,304 bytes of
music player code.

| Address range   | Contents |
|-----------------|----------|
| &825C – &176D4  | Game code. The entry point is &825C. |
| &176D4 – &49E70 | Data: the game's workspace (r12 = &17704), with its texts, pictures and maths tables (see below). |
| &49E70 – &5353C | The embedded music player module and its tables (see below). |
| &5353C – end    | Data: the player's workspace, then the music and samples. |

### The game's data

The game addresses all of its data from r12 = &17704. `names.txt` names
each field (`ws` lines, offsets from r12). In order:

| Offset from r12   | Contents |
|-------------------|----------|
| &0 – &2A0         | Variables: game state, controls, score, camera and view. |
| &2A4 – &CC0       | Object lists (`objects`, `enemies`, `rocks`, `debris`, `active`), the camera ring and the spawn table. |
| &CC8 – &1CF0      | Sprite offsets and the shades of the 28 face colours. |
| &1CF0 – &4FC0     | The face store for the depth sort, the stars and the dust. |
| &4FC0 – &57C0     | The music player's stack. |
| &57C0 – &5C8C     | Texts, each line &FF-terminated. |
| &5C8C – &12650    | Sprites, the font, icons and pictures (HUD, title, menu). |
| &1275C – &32768   | Maths tables: sine, arcsine, reciprocal and square root, in the game's packed floats. |

The spawn table holds waves for levels 1 to 3 only. The code allows 20
levels, but the demo's time limit (&640 to &A3F frames) ends play before
level 4 can start.

Some bytes between the fields are never read: they hold what was in
memory when the program was saved. Around &19300, for example, are lines
of tokenised BBC BASIC (`DisPoint`, `FindPoint`, `select structure`),
which look like part of the author's 3D object editor. The lists also
hold stale pointers until the game rebuilds them.

### Data formats

**Screen.** Mode 13: 320 x 256 pixels, one byte a pixel, &140 bytes a
row, two banks (the game draws in one while the other is shown). The game
never changes the palette, so the colours are VIDC1's default 256-colour
palette. A pixel byte has the bits B3 G3 G2 R3 B2 R2 T1 T0. Each 4-bit
gun is its two high bits from the byte and the two tint bits T1 T0: for
example red = R3 R2 T1 T0.

**Pictures.** Two words {width in bytes, height}, then the rows, top
first. `rect_copy` copies plain rows (width x height bytes).
`rect_copy_masked` reads a data word and a mask word for each word of a
row (2 x width x height bytes) and stores (screen BIC mask) OR data. The
width is always a multiple of 4.

| Picture | Format | Size |
|---------|--------|------|
| `hud_top`, `hud_top_left`, `hud_left`, `hud_top_right`, `hud_bottom` | plain | 152 x 29, 84 x 15, 12 x 19, 12 x 45, 64 x 4 |
| `hud_gauge_l`, `hud_gauge_r` | masked | 32 x 27, 28 x 27 |
| `game_over_picture`, `level_picture` | masked | 108 x 12, 60 x 12 |
| `acorn_picture`, `rtfm_picture`, `keys_picture`, `mouse_picture` | masked | 16 x 16 (keys 32 x 16) |
| `title_logo`, `title_band`, `title_ship` | masked, plain, masked | 88 x 46, 92 x 40, 64 x 46 |

**Sprites.** 12 x 12 pixels, &120 bytes: each row is (data, mask) x 3
words, drawn as for masked pictures. The digits, the radar icons and the
life icons use this format; `sprite12_nomask` draws one without its mask.
The lamp icons are &90 bytes, 12 x 12 without a mask.

**Font.** 45 characters, `0` to `\` in ASCII order, &70 bytes each: 7
rows of (data0, mask0, data1, mask1), so 8 x 7 pixels. A space moves 8
pixels on; &FF ends a string.

**Run-length pictures.** `title_rle` holds three, &132 bytes apart. Each
run is (x offset, count) then count bytes; the next run is one row up. A
count of 0 ends the picture.

**Star sprites.** `sprite_offsets` gives each sprite's offset in
`sprite_data`. A sprite row is a start column and a length (a length of 0
ends the sprite), then the pixel bytes.

**3D objects.** 28 records from &7F42C, listed in `objects`. The header
gives the offsets (from the record) of the world, rotated and screen
vertex arrays at +8, +&C and +&10, and of the face list at +&14; the rest
holds the type, strength, reload, rates, velocity and the 3 x 3 matrix as
floats. The model's vertices start at +&D4: (x, y, z) integer triples,
ending &80000000. A face is 12 bytes: four vertex numbers (one a byte), a
word with the face number in its top byte and the colour in its low byte,
and a light factor. Colour c selects 48 bytes at `shades` + 48c: 24
halfwords, each a two-pixel colour, darkest to lightest. Colour 23 is the
exhaust, which flickers when the thrust is on.

**Numbers.** See "Floating point" below: a value is two words (m, e), m
x 2^-e. The maths tables pack a float in one word: the exponent in the top
byte and a signed 17-bit mantissa below it.

**Music.** See "The embedded music player" and `tools/tune2midi.py`.

### Start-up

At &825C the program sets r12 to its workspace. It sets the screen mode with
VDU 22, sets the mouse pointer with OS_Word &15 and hides the cursor. It
finds the screen memory with OS_ReadVduVariables and OS_ReadDynamicArea.

Then it applies the relocation table at &179A8. Each entry is an offset. The
program adds the load address &825C to the word at that offset. The value
&80000000 ends the table. All of the entries point into the data at &7F42C
and after.

The program then finds the processor type. It shows "switching to ARM2 mode"
or "switching to ARM3 mode" and keeps the result at [r12,#&14C].

### The embedded music player

Proggy contains a complete RISC OS relocatable module:
"DSymphonyPlayer 1.00 (22 Feb 1993) © BASS 1991/92, Freeware". It plays music
in the Digital Symphony format. The header is at &49E70:

| Offset | Entry |
|--------|-------|
| +&39C  | Initialisation (&4A20C) |
| +&428  | Finalisation (&4A298) |
| +&344  | Service call handler (&4A1B4) |
| +&38   | Title string |
| +&48   | Help string |
| +&84   | Command table |
| —      | SWI chunk &45880 |
| +&438  | SWI handler (&4A2A8) |
| +&4F4  | SWI name table |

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

#### How the player works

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

### Routines with no references

These routines are complete but nothing in the binary calls them:

| Address        | What it seems to do |
|----------------|---------------------|
| &16874–&16964  | High-score name entry. Reads keys with OS_Byte &91 into a 9-character name and handles Return (&0D) and Delete (&7F). It sets game state 0 when done. |
| &4EBE8         | A timing routine with OS_ReadMonotonicTime. It ends with `B &4A5EC`. |

Nothing branches to &51AC8 either, but it is used: it lowers the VU levels of
voices 4 to 7. With eight voices `dsym_set_rate` patches the return at &51AC4
so that the code runs on into it.

## RISC OS calls

The program makes these SWI calls. The names come from Arculator's SWI table.

| SWI | Use |
|-----|-----|
| OS_Byte, OS_Word | Read the keyboard and the mouse; set the screen bank and similar functions. |
| OS_WriteC, OS_WriteI (VDU 12, 16, 17, 19, 22), OS_Write0 | Set the screen mode and the palette; clear the screen; write text. |
| OS_RemoveCursors | Hide the text cursor. |
| OS_ReadVduVariables, OS_ReadDynamicArea | Find the screen memory. |
| OS_File | Load files. |
| OS_BinaryToDecimal | Show the score. |
| OS_ReadMonotonicTime | Timing. |
| OS_ReadUnsigned | Read a number from a string. |
| OS_EnterOS, OS_IntOff, OS_IntOn | Supervisor mode and interrupt control, probably to access the hardware directly. |
| Sound_Configure, Sound_Enable, Sound_Stereo, Sound_Volume | Set up the sound system. The music player is inside the program. It uses no separate player module. |
| Joystick_Read | Acorn joystick controls. |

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

| Macro  | Words | Copies | Operation |
|--------|-------|--------|-----------|
| FADD   | 36    | 144    | (r2,r3) := (r2,r3) + (r0,r1), then normalise |
| FMULSP | 17    | 111    | (r0,r1) := (r0,r1) × (sp,lr) |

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

| Row | Setting |
|-----|---------|
| 0 | The ship (`ws.ship`, 0 or 1). Ship 1 rolls where ship 0 yaws. |
| 1 | The control method (`ws.control`). It also sets the keys and the inertia. |
| 2 | The turn speed (`ws.turn_speed`, 8 to &40). It also sets the mouse speed. |
| 3 | The inertia (`ws.inertia`, &C0 to &100). |

| Control | Turn | Thrust | Fire | Special |
|---------|------|--------|------|---------|
| 0 Mouse | Mouse | Select | Adjust | Menu |
| 1 Acorn joystick (Joystick_Read) | Stick | Space | Return or button | Shift |
| 2 Joystick at &33A0000 | Stick | Space | Return or button | Shift |
| 3 Keyboard | ' / pitch, X Z yaw | Space | Return | Shift |
| 4 Keyboard | S X pitch, . , yaw | Space | A | / |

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

| State | Meaning |
|-------|---------|
| 0 | Title and attract screens. Escape quits to the desktop. |
| 1 | Playing. Escape sets the lives to 0 and kills the ship. |
| 2 | High-score name entry. Nothing sets this state: the name-entry routine at &16874 is never called, and the checks for state 2 are dead code. |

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

| Address | Name | What it does |
|---------|------|--------------|
| &825C   | start | Start-up: screen mode, joystick probe, relocation, CPU test, music. |
| &8444   | main_loop | The frame loop. |
| &85C4   | play_state | Game state 1: level change. |
| &8710   | player_dead_check | Lives and game over. |
| &91C8   | player_input | Controls to turn rates; thrust, fire and special. |
| &9D74   | special_launch | Launches object 6 from the ship. |
| &16484  | options_menu | The title screen variations menu. |
| &16964  | frame_end | Bank swap, frame timing and Escape. |
| &16A2C  | quit | Return to the desktop. |
| &49E9C  | dsym_call | Calls the music player's SWI handler. |
| &16A54  | text_plot | Draws a string with a mask, from the font at ws+&65EC. |
| &16B70  | text_shadow | Draws only the mask of a string: a silhouette. |
| &16C54  | block12_copy | Copies a 12 × 12 block without a mask. |
| &16CD4  | sprite12_nomask | Draws a 12 × 12 masked-format sprite without its mask. |
| &16D6C  | sprite12_masked | Draws a 12 × 12 sprite with its mask. |
| &16F58  | clear_rect12 | Clears a rectangle 12 rows high. |
| &17150  | object_transform | Rotates and projects a 3D object; culls back faces and builds the face list. |
| &17448  | rle_plot | Draws run-length data. |
| &17478  | rect_copy | Copies a rectangle without a mask. |
| &174D8  | rect_copy_masked | Copies a rectangle with a mask. |
| &17554  | joystick_probe | Looks for the &33A0000 joystick. |
| &176D8  | joystick_read | Reads the &33A0000 joystick. |

In the drawing routines r9 is the screen address and sp is a source pointer,
not a stack. A row of mode 13 is &140 bytes.

The binary also contains the strings "switching to ARM2 mode" and "switching
to ARM3 mode". The program has different code paths for the ARM2 and the ARM3
(for example, the cache).

## Contents of this directory

| Path | What it is |
|------|------------|
| `proggy.s` | The annotated disassembly listing of `Proggy`. This is the main reference. |
| `tools/disarm.py` | The ARM2/ARM3 tracing disassembler that makes `proggy.s`. |
| `names.txt` | Names and comments for the listing: workspace fields, routine labels, block comments and float macros. |
| `seeds.txt` | Extra entry points, data tables and patch slots for `disarm.py`. Each entry has a comment that gives the evidence for it. |
| `untraced.txt` | Runs of untraced words that look like code. It is empty when the trace is complete. |
| `tools/coverage.py` | Measures how much of `proggy.s` is documented: named workspace fields and commented code. |
| `tools/pics2png.py` | Writes the pictures, sprites and font from `proggy.bin` as PNG files (`pics2png.py proggy.bin pics`); `--full` reads the full game's `Maincode`. It checks each picture's header against the size of its field, so it also tests the formats below. Git ignores `*.png`. |
| `tools/models2png.py` | Draws each distinct 3D model in the object table, flat-shaded from the front and from behind, with the game's colours (`models2png.py proggy.bin models`, or `--full`). Git ignores `*.png`. |
| `tools/ws2h.py` | Writes the workspace fields in `names.txt` and `full/names.txt` as `Workspace.h` and `Workspace.c` in `libraries/Magnetoids/Engine` for the C port: `python3 tools/ws2h.py names.txt full/names.txt libraries/Magnetoids/Engine`. Run it again after a change to the `ws` lines. |
| `tools/port_names.py` | Moves the names and seeds of the demo to the full game (see "The full game's listing"). |
| `tools/tune2midi.py` | Writes the tune from `proggy.bin` as a MIDI file (`tune2midi.py proggy.bin title.mid`), one track per instrument; `--full` reads the full game's `Maincode`. Notes, volumes, speed and tempo only: no slides or vibrato. The output holds the original music, so git ignores `*.mid`. |
| `proggy.c` | Ghidra decompiler output for `Proggy`: 93 functions, about 72,000 lines. |
| `loadcode.c` | Ghidra decompiler output for `LoadCode`. |
| `ghidra/DecompileAll.java` | Headless Ghidra script. It disassembles from the entry point and from a list of start addresses, then decompiles each function. |
| `ghidra/seeds.txt` | Function start addresses: BL targets, `STMFD sp!,{...,lr}` prologues and the code after a return. |
| `ghidra/proj*/` | Ghidra projects. |

Git holds only the tools, the names, the seeds and the documents. The
`.bin` copies of the original and all the generated files (`proggy.s`,
`proggy.c`, `loadcode.c`, the Ghidra projects) contain the original
program, so `.gitignore` keeps them out. Copy `Proggy` to `proggy.bin` and
`LoadCode` to `loadcode.bin` from your own `!MGNTOIDS`, then run the
commands below to make them again.

## The disassembler

To make the listing again:

```sh
python3 tools/disarm.py proggy.bin 0x825c 0x825c --seeds seeds.txt \
  --names names.txt --swis ~/src/arculator/src/debugger_swis.c -o proggy.s --report untraced.txt
```

`disarm.py` follows the control flow from the entry point and the seeds. Code
that the trace reaches is disassembled. All other bytes are shown as data
(`DCB` strings or `DCD` rows). The tool does these things:

- It follows `B`, `BL` and conditional branches. A walk stops at an
  unconditional branch, a write to pc or OS_Exit.
- It decodes jump tables of the form `ADD pc,pc,Rm,<shift>`. The number of
  entries comes from the `CMP Rm,#N` before the jump.
- It tracks constant addresses in registers (`ADR`, then `ADD`/`SUB` with an
  immediate). The listing shows each computed address. An address that is
  computed and contains code-like words becomes a new routine.
- It marks literal pools, words that are both code and data, and words that
  are written at run time.
- It names each SWI from Arculator's table and shows the target of each
  literal and `ADR`.

Each line of `seeds.txt` is `address kind [count] [name]`:

| Kind              | Meaning |
|-------------------|---------|
| `code`, `func`    | Start tracing here (`func` gives a `sub_` label). |
| `data`            | COUNT words of data. The tracer does not decode them. |
| `jumptable N`     | N branch words. Each one is traced. |
| `ptrtable N`      | N words that are addresses of code. |
| `patch N STRIDE BY` | N patch slots, STRIDE bytes apart, written by the code at BY. |
| `stop`            | End a walk here. |

Each line of `names.txt` is a keyword and its arguments:

| Keyword | Meaning |
|---------|---------|
| `workspace BASE FROM TO` | r12 holds BASE in the code from FROM to TO. |
| `ws OFFSET SIZE NAME` | A workspace field. Shown as `ws.NAME`; its address as `&ws.NAME`. |
| `label ADDR NAME` | Name an address. |
| `note ADDR TEXT` | A comment at the end of the line. |
| `\| ADDR TEXT` | A comment line above the address. Repeat it for more lines. |
| `callnames ADDR rN PREFIX A,B,...` | A BL to ADDR picks an operation by the value in rN; the listing names each call `PREFIX_X`. |
| `macro NAME ADDR N TEXT` | The N words at ADDR are an inlined sequence. Every copy is marked. |

For the workspace names the tool does two flow analyses of r12 over the game
code. It names a field where r12 can hold the workspace address. It gives a
warning where r12 can also hold another value.

Labels use these prefixes: `sub_` for routines, `L_` for branch targets and
`d_` for addresses that are used as data.

To run the decompiler again:

```sh
JAVA_HOME=/opt/homebrew/opt/openjdk@25 \
  /opt/homebrew/opt/ghidra/libexec/support/analyzeHeadless ghidra proj \
  -import proggy.bin -overwrite -processor ARM:LE:32:v4 \
  -loader BinaryLoader -loader-baseAddr 0x825c \
  -scriptPath ghidra -postScript DecompileAll.java \
  "$PWD/proggy.c" 0x825c "$PWD/ghidra/seeds.txt"
```

After that, a short Python step puts the SWI names (from
`~/src/arculator/src/debugger_swis.c`) into each `software_interrupt()` call
as a comment.

## Status and limits of the current output

- `proggy.s` covers all of the code that the tracer can find: 89,924 bytes,
  with 1,981 labels. No untraced code-like runs remain.
- `python3 tools/coverage.py proggy.s` reports 100%: all 127 workspace
  fields have names and all 22,513 instructions are under a comment. An
  instruction is covered when a comment is no more than a few instructions
  before it; a copy of an inlined macro or an unrolled step counts once.
  Coverage measures that each part is explained, not that each explanation
  is complete. The data regions are not yet all described.
- Code that is reached only through an address in a register that the tracer
  cannot follow (for example, an address loaded from the workspace) can still
  be missing. The data regions must be checked by hand as they are documented.
- The Ghidra output (`proggy.c`) is raw decompiler output. It does not compile and it has no
  names or types (`iVar1`, `puVar62`).
- The game is hand-written assembler with few BL calls. Ghidra therefore makes
  a small number of very large functions. `entry` contains most of the main
  loop. Jump tables and computed branches (`ADD pc, ...`, `LDR pc, ...`) are
  not all followed yet, so parts of the code are not disassembled.
- Ghidra has no 26-bit ARM2 processor, so this work uses ARMv4. The ARM2 keeps
  the processor flags in R15, so returns that restore the flags (`MOVS pc,lr`
  and `LDM ...^`) can decompile incorrectly.
- The `software_interrupt()` calls do not show their register arguments
  (R0–R7).

## Next steps

1. Done: disassemble all of the code (`proggy.s`).
2. Done: name the routines and comment all of the code (see `names.txt`).
3. Done: document the formats (see "Data formats"): the screen and
   palette, the pictures, sprites and font, the 3D objects and the music.
4. Done: write the C99 and SDL3 port from that documentation. It reads
   its data from the original `Proggy` file. See "The C port".
5. Started: analyse the full game. See "The full game".

## The full game

The full game is in `original/full/!Mgntoids`:

| File       | Size    | What it is |
|------------|---------|------------|
| `!Run`     | 58 B    | Obey file. Runs `Loader`, asks for a 648K WimpSlot and runs `MainCode`. |
| `!Sprites` | 864 B   | Filer icon. |
| `Loader`   | 219 B   | Utility (&FFC), position independent. |
| `Maincode` | 621,992 B | Game code and data. Load and execution address &A000. |

Copy `Maincode` to `full/maincode.bin` and `Loader` to `full/loader.bin`.

**Loader.** It gives the error "Please quit Digital Symphony before running
Magnetoids" if OS_Module 18 finds the `Digital_Symphony` module. It shrinks
dynamic areas 0 to 5 as far as they go (OS_ChangeDynamicArea by
-&1000000), then sets the screen area to &28000 bytes: two banks of
mode 13. If the screen area is then smaller than &28000 it gives the error
"Could not claim required screen memory". This replaces the demo's
MemAlloc, `LoadCode` and `Logodump`: the full game has no loading logo.

**Maincode.** It is the demo's program with additions. The code is the
same except where the list below says otherwise; most other differences
are the changed offsets of the workspace data. The game code runs from
&A000 to &19B20 and r12 is &19B50.

The workspace variables and the object lists (offsets &0 to &CC0) keep
their offsets. The spawn table grows from 3 levels to 20 (&C0 to &500
bytes), so the fields from `sprite_offsets` to `level_picture` move by
+&43C. The new "HIGHSCORES" picture (`hiscore_picture`, 2792 bytes)
moves the fields from `acorn_picture` to `sounds` by +&F24, and &234
bytes of zeros after `sounds`, which nothing reads, move the maths tables
by +&1158. The other pictures, sprites and the font are the demo's;
`pics2png.py --full full/maincode.bin OUTDIR` writes them.

Differences found so far:

- **No time limit.** The demo's time limit code (&91E0 and &1621C in the
  demo) and the "DEMO VERSION" line are gone.
- **20 levels.** The spawn table holds all 20 levels. It also spawns
  types 3, 4 and 7, for which the demo has no objects. The enemies, by
  their behaviour (most of it already in the demo's code) and the
  texts:

  | Type | Strength | Points | First level | What it is |
  |------|----------|--------|-------------|------------|
  | 0, 1, 2 | 20, 30, 20 | 70, 150, 70 | 1, 4, - | fighters, as in the demo (2 is never spawned) |
  | 3 | 45 | 170 | 8 | probably the sniper: keeps its distance and fires |
  | 4 | &1001E | 4500 | 14 | probably the space station: arrives 32768 away with its four type 5 escorts; each escort destroyed takes &4000, so it can only die once all four are gone |
  | 5 | 300 | 250 | 14 | probably the moid guns: the station's escorts |
  | 6 | 1000 | 5000 | 7 | the magnetoid: lays rocks |
  | 7 | 300 | 1000 | 11 | launches a type 8 every 130 frames |
  | 8 | 20 | 70 | - | the fighter that type 7 launches |

  Levels 7 and 16 hold only a magnetoid and levels 14 and 18 only a
  station; these are the levels with their own music.
- **67 objects** instead of 28. New are types &32 and &33, four of type
  3, four of type 5 (the escorts of type 4), type 7, four of type 8, more
  rocks and a type &18 cluster.
- **New models.** Types 3 (35 vertices), 4 (156 vertices, which brings
  its type 5 escorts as in the demo's code), 5, 7, 8, &18, &32 and &33
  (136 vertices) have models of their own; the rest of the demo's models
  are kept, and types &B, &C and &E get copies of the power-up model &A.
  Only type 7's behaviour is new code; types 3 to 6 behave as the
  demo's code already says.
  Object 7 is now the drone (&32), which power-up &E brings; in the demo
  object 7 is a type &F object, so the drone code had nothing to fly.
  The drone takes the ship's position and orientation (&BE80) before the
  ship moves, so it flies one frame behind. Nothing sets its velocity
  when it joins: it keeps 0 x 2^-1 from the data, and adding that zero
  to its position loses the position until drag has raised the zero's
  exponent past it. So for about 10 frames the drone is drawn near the
  origin, then it settles on the ship.
  Object 8 (&33) is the Earth, a globe of radius about 900 coloured as
  sea and land, that spins beside the ship during the name entry. Type
  &18 is four type 8 fighters joined at their tails, noses outwards. Like
  the rock &17, which holds four type 2 fighters, it breaks into four
  (byte +&48 gives the type of the pieces). It spawns with a second turn
  rate at +&84, four times larger, in place of the one at +&88.
- **Type 7 launches type 8.** A new routine (`launch_fighter`, called from
  the enemy steering at &14D74) counts down the launcher's +&2C. When it ends
  it reloads it from +&30 and starts an inactive type 8 object at the
  launcher: same position, orientation and velocity, moved back along the
  launcher's third axis by 256. The new object joins the enemies list.
- **High-score table.** At game over (&A6B4), a score above third place
  (`hiscore_3`) goes into the table of three scores (`hiscore_1` to
  `hiscore_3`) and the rows of the table text move down. Then
  `game_state` becomes 2: the name entry, which the demo has but never
  reaches, takes the name under a new picture (`hiscore_picture`). The
  default table is JARED 25000, 10000, 5000 (the demo has 50000, 20000,
  10000).
- **Cheat code.** On the title screen (&182D4), OS_Byte &7A reads the key
  that is down and compares it with a table of 17 key numbers + 1 at ws
  &1352C (`cheat_keys`): GORT THE LEADCOAT. `cheat_pos` (the demo's
  `demo_time`, ws &19C) counts the keys; a wrong key sets it to &14,
  which ends the check until the program runs again. After the last key,
  `cheat` (ws &150) becomes 1 and the palette flashes.
- **Level skip.** With `cheat` = 1, during play (`level_skip`), Page Up ends the
  level and Page Down goes back one level (level - 2, then the usual + 1).
  Each removes all the rocks and gives each enemy strength -1.
- **Thrust and rapid-fire power-ups time out.** The demo sets
  `thrust_time` and `rapid_time` to 900 frames but never reads them. The
  full game counts each down and, at 0, takes the power-up away with
  sound +&14: the thrust exponent goes back to &C, and the reload period
  back to 8 for ship 0 or 5 for ship 1.
- **Music.** The song and samples are longer. A level starts with song
  position &40 once (the demo plays 26 to 32). Levels 7, 14, 16 and 18
  (`level` 6, &D, &F and &11) loop other positions, and skip the arrival
  phrase; the demo used levels 2, 13, 15 and 17. The arrival phrases move
  from positions &19 (a rock) and &18 (an enemy) to &3F and &3E. The song has 65
  positions and 142 patterns (the demo: 33 and 71). Positions 0 to 23,
  the title tune, are unchanged; 24 to 32 (the arrival phrases and the
  demo's level tune) and their patterns &3E to &46 differ; 33 to 64 are
  new. `tune2midi.py --full full/maincode.bin out.mid --first N --last N`
  converts it.
- **Texts.** ENEMY SPACE STATION AHEAD replaces DEMO VERSION. No code
  shows it, nor the texts the demo already has but never shows: MOID GUN
  AHEAD, WATCH OUT !, SNIPER APPROACHING, HEY! DID YOU CHEAT?, CONGRATS
  COMMANDER !, AUTO-CENTERING:, GUNBOAT and TIE FIGHTER (names for the
  two ships). There is no ending after level 20: from `level` 20 on, the
  spawn lists of `level` 6 to 19 repeat, as in the demo.

### The full game's listing

`tools/port_names.py` moves the demo's names and seeds to the full game.
It aligns the two files word by word (branch offsets ignored), then moves
each address in `names.txt` and `seeds.txt` by its aligned run. A
workspace field whose bytes differ (stale pointers, for example) moves as
the nearest moved field below it. A routine that starts with the r12
set-up (whose two words always change) is placed from the word after it.
Lines that do not map are written as `#?` comments. A run gives four:
the comments on the demo's time limit and "DEMO VERSION", which have no
place in the full game. They have been removed from `full/names.txt`. The
alignment takes some minutes and is cached in `full/align.txt`.

```sh
python3 tools/port_names.py proggy.bin 0x825c full/maincode.bin 0xa000 \
  names.txt seeds.txt full
python3 tools/disarm.py full/maincode.bin 0xa000 0xa000 --seeds full/seeds.txt \
  --names full/names.txt --swis ~/src/arculator/src/debugger_swis.c \
  -o full/maincode.s --report full/untraced.txt
```

The tracer finds 91,628 bytes of code (the demo has 89,924) and no
untraced code-like runs. With the new code named and commented,
`coverage.py` gives 135 of 136 fields named (the other, &65BE0, is only
a step in the address sum for `debris_pool`) and all 22,939
instructions covered. A moved comment can be wrong where the code it
describes changed; those found so far are corrected. `full/names.txt` and `full/seeds.txt` are now the files to edit by hand;
running `port_names.py` again overwrites them.

## The C port

The port follows the layout and conventions of the author's
[Chase H.Q. in C](https://github.com/dpt/ChaseHQ):

| Path | What it is |
|------|------------|
| `include/Magnetoids/Magnetoids.h` | The public interface: create, run and destroy the game; the host's services. |
| `libraries/Magnetoids/Engine/Main.c` | The game code, translated routine by routine in address order. Its notes give the conventions. |
| `libraries/Magnetoids/Engine/Os.c` | The RISC OS calls that the game makes (VDU 22, OS_Byte, OS_Word, OS_ReadVduVariables), on top of the host. |
| `libraries/Magnetoids/Engine/DSymphony.c` | The embedded music player (&49E70): the SWIs, the song and effects, and a stereo mixer. |
| `libraries/Magnetoids/Engine/Memory.h` | Loads and stores at the original ARM addresses. |
| `libraries/Magnetoids/Engine/Float.h` | The software floating point (one function for each inlined macro) and ARM shift semantics. |
| `libraries/Magnetoids/Engine/Workspace.h`, `Workspace.c` | The workspace field offsets of each game, made by `tools/ws2h.py`. |
| `apps/sdl3/Main.c` | The SDL3 host. |
| `tests/FloatTest.c` | Checks the floating point against hand-worked results. Run `ctest --test-dir build`. |
| `tests/SoundTest.c` | Runs the title screen headless for 8 s of sound and checks the tune's levels, rate and pacing. CTest runs it twice: `SoundTest` with Proggy as `proggy.bin` in the repo root and `SoundTestFull` with Maincode as `full/maincode.bin`. Each is skipped when its file is missing. |
| `tests/PlayTest.c` | Plays the full game headless: starts a game, flies with fire held, then ends it with a score of 50000 and types a name. Checks the lives, level and score while flying, the new high-score table and the name in it. It needs `full/maincode.bin`; CTest skips it otherwise. |
| `tests/DroneTest.c` | Plays the full game headless through its new code: types the cheat, skips with Page Up to level 11, waits for a carrier (type 7) to launch a fighter (type 8), puts a drone power-up on the ship and checks that the drone flies with it, then ends the game and checks that the drone goes with the ship. It needs `full/maincode.bin`; CTest skips it otherwise. |

The port runs either game. It tells them apart by the file's size: it
loads the demo's `Proggy` at &825C and the full game's `Maincode` at
&A000, where the original loaders put them, and keeps the original
addresses. A layout chosen at load time gives each game's base,
workspace address and field offsets, so `ldr_ws(screen)` reads the right
word in either game. The full game's extra code (the high-score table and
name entry, the title cheat and level skip, the power-up timeouts, the
drone that follows the ship and the carriers' fighters) runs behind
checks on the game. In the demo, `ldr_ws(screen)` in the C is
`LDR rN, [r12, #&144]` in the listing. Screen memory is two mode
13 banks that end at &2000000, as on RISC OS.

Build and run:

```
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/magnetoids path/to/!MGNTOIDS/Proggy
./build/magnetoids path/to/!Mgntoids/Maincode
```

Translated so far: `start` (&825C), `main_loop` (&8444), `play_state`
(&85C4), `player_dead_check` (&8710), `respawn` (&886C), `spawn_wave`
(&89D0), `camera_update` (&90A8), `player_input` (&91C8), `fire`
(&97C0), `special_launch` (&9D74), `move_objects` (&9F04), the turns
(&9FAC, &B43C and &C8CC), the matrix normalisation (&DD5C), the deaths, break-ups, debris
and drops (&E56C to &11044), the drag, movement, lifetimes and
collisions (&11048 to &11BC8), the steering, magnet, enemy fire, rock
laying and thrust (&11BCC to &137EC), the object transform, projection
and face culling (&137F0 to &13B9C), the stars, dust, face sort, title
and face drawing (&13BA0 to &156A8), the HUD (&156AC to &16094), the
title screen, variations menu and ship swap (&16098 to &16870), the
unreferenced high-score name entry (&16874), `frame_end` (&16964), `quit` (&16A2C), `text_plot` (&16A54),
`text_shadow` (&16B70), the 12 x 12 sprite and clear helpers (&16C54 to
&1714C), the title model transform (&17150), `rle_plot` (&17448),
`rect_copy` (&17478), `rect_copy_masked` (&174D8), `joystick_probe`
(&17554) and `joystick_read` (&176D8). That is all the game's code. The
name entry is kept as a section that nothing goes to, as in the
original; the full game uses it after a high score. The SDL3 host
captures the mouse, which steers the ship, and passes typed characters
to the game's keyboard buffer through the `read_key` service for name
entry.

`DSymphony.c` translates the embedded DSymphony player: the SWIs the
game calls, the song and effect ticks, the 36-note period tables and the
mixer. The port has no sound interrupt, so `Os.c` runs the player's
buffer fill at each vertical sync until the host has about 80 ms of
sound queued. The mixer converts the VIDC's log samples to linear and
pans each voice into 16-bit stereo at the player's own rate (41667 Hz
on the title, 20833 Hz in play). The SDL3 host gives that to an SDL
audio stream, which converts the rate; without an audio device the
game plays silent.

### How the port differs from the original

In the C, a comment that starts `Conv:` marks each place where the port
does not do what the original does. This list gathers them by kind.
`grep -rn Conv: libraries` finds each one in place.

**Hardware and RISC OS, given by the host.**

- RISC OS calls go to `Os.c`, which keeps their state in `State.h`
  (`State.h`).
- Only the mode 13 screen layout exists. The game asks for mode 15 and
  then for mode 13 with shadow banks, but both have the same size
  (`Os.c`).
- The VDU driver takes only VDU 22, the one code that the game sends
  (`Os.c`).
- `Os.c` keeps the mouse position. It moves the position by the host's
  mouse motion times the multipliers and keeps it inside the bounding
  box (`Os.c`).
- A number that does not fit its buffer is cut off where RISC OS would
  return "Buffer overflow". The game's numbers always fit (`Os.c`).
- There is no Joystick module, so `XJoystick_Read` fails and the game
  goes on without it (`Main.c`, at $94D4 and in the title).
- The joystick interface at &33A0000 reads as &FF, as an empty podule
  slot does, so `joystick_probe` finds none. The original enters SVC mode
  to reach it; the port does not need to (`Os.h`, `Main.c`).

**Timing.**

- The count-down that tells an ARM2 from an ARM3 is left out. A host
  takes no measurable time over it, so the game always takes the ARM3
  path (`Main.c`, `start`).
- The pause that lets the start-up message be read counts vertical
  syncs, 65 of them (1.3 s), not &800000 loop passes (`Main.c`).
- Loops that busy-wait on keys wait for a vertical sync on each pass, so
  that the host can see the keys and the window (`Main.c`).
- Other delay loops are left out: &80000 passes after the pause, and
  &1000 in `joystick_read` (`Main.c`).
- The host has no keyboard buffer, so OS_Byte &91 always finds it empty.
  Only the unreferenced name entry reads it (`Os.h`).

**Sound.**

- There is no sound interrupt. At each vertical sync, `dsym_pump` runs
  the player's buffer fill until the host has about 80 ms of sound
  queued (`DSymphony.c`, `Os.c`).
- The mixer makes 16-bit stereo, sample by sample. It converts the
  VIDC's log samples to linear and pans each voice by its stereo
  position. The original mixes each voice into its own lane of the DMA
  buffer with unrolled loops, and the VIDC pans the lanes. Stereo
  positions go to the mixer, not to `Sound_Stereo`.
- There is no sound system to set up, save or put back.
  `DSym_Configure` only marks the player as ready; the port does not
  wait for new buffers to be taken.
- The port takes the 24 MHz VIDC clock. It does not time buffers to
  find the clock or work out tick lengths for the other two clocks. The
  player's patches of its own code for the voice count become reads of
  the counts.
- The pitch table is built at once with a direct division. The clock
  cancels out of the original's 48-bit sums, so the values are the same.
- Sample conversion takes the full `Sound_Volume`, 127, so it lowers no
  sample.
- With r6 set, `DSym_PlayInstrPacked` starts the voice's last queued
  note at once. The original waits for the interrupt to start it.
- SWIs that only return values do nothing, because the game uses none
  of their results. `DSym_PlayInstr` is not translated: the game does
  not call it. Effect &31 makes no up-call.
- At the end of a song the original stores sp as the "ended" flag; the
  port stores 1.

**Registers and the stack.**

- `quit` returns to `magnetoids_run`. The original keeps sp and lr in
  `ws.saved_sp` and reloads them (`Main.c`).
- Values that the original keeps in registers across its sections, or
  in sp, become state fields or locals (`State.h`, `Main.c`).
- The object transform keeps its object pointer in a literal word at
  &13940 (self-modifying code), to free every register for the matrix.
  The C needs no such trick (`Main.c`).
- Where the original passes a register that only happens to hold a
  value, the port passes a fixed one. Most sound calls pass r6, the
  "wait" flag, with whatever a sum left in it, which is almost never 0;
  the port passes 1 (`Main.c`).
- Loads and stores that the original does at unaligned or halfword
  addresses, which the ARM rotates, become byte loads (`Main.c`).

**Structure.** These change the code's shape, not what it does.

- Code that the original inlines (list appends, the readers' tail, the
  piece makers, the edge code and others) becomes one function (`Main.c`,
  `Float.h`).
- Unrolled stores become loops or tables: the screen clear, the HUD
  badge and the spans of the HUD (`Main.c`).
- Loads that the original makes and does not use are left out, as are
  compares whose result nothing reads (`Main.c`).

**Safety.** The port does not write where the original would.

- With no free object, the piece makers make no piece. The original
  writes over the end marker (`Main.c`).
- The search for a free group of objects gives up at the end of the
  table. The original reads past it (`Main.c`).

**Kept as in the original.** Many notes record behaviour that looks
wrong but is kept, because the game depends on it or a player would see
it. They say "quirk preserved" or "bug preserved". Examples:

- The floating point keeps the ARM's 32-bit products, its signed byte
  search and its normalisation tests (`Float.h`).
- A shift by a negative amount acts as the ARM's shift by 32 or more
  (`Main.c`).
- MUL and MLA sums wrap at 32 bits (`Main.c`).
- `joystick_read` tests r0 where it means r2, so a branch is always
  taken (`Main.c`).
- The player's pattern loop effect stores its jump through the
  parameter as an address (`DSymphony.c`).
- Searches that do not stop at the end marker still do not, where the
  data keeps them in range (`Main.c`).

## Licence

The reverse engineering, documentation and port are under the MIT licence.
See `LICENSE`. The original Magnetoids files (`proggy.bin`, `loadcode.bin`,
`title.mid` and the contents of `original/`) are not covered. They remain the
work of their authors and are distributed under the terms in the game's
`!Help` file.
