# Files and data formats

How the demo is packaged and how `Proggy` lays out its code and data.
The full game differs as `full-game.md` describes.

## The demo's files

The demo is the application `!MGNTOIDS`. It contains these files:

| File       | Size   | What it is                                                                                                                                                      |
| ---------- | ------ | --------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `!Run`     | 187 B  | Obey file. Loads MemAlloc, sets the system areas (RMA, fonts, sprites, RAMFS and system) to zero, kills MemAlloc, asks for a 513K WimpSlot and runs `LoadCode`. |
| `!Help`    | 4 KB   | Instructions, controls and credits.                                                                                                                             |
| `!Sprites` | 864 B  | Filer icon.                                                                                                                                                     |
| `MemAlloc` | 2.6 KB | Relocatable module (MemAlloc util 0.11, 6 Dec 1988). It gives the `*RMASize`, `*FontSize` and similar commands that `!Run` uses.                                |
| `LoadCode` | 604 B  | Absolute loader, run at &8000.                                                                                                                                  |
| `Logodump` | 9.7 KB | Title logo, loaded straight into screen memory.                                                                                                                 |
| `Proggy`   | 512 KB | Game code and data, run at &825C.                                                                                                                               |

The tools expect copies of `Proggy` and `LoadCode` as `proggy.bin` and
`loadcode.bin` in the repository root. The full game's files are in
`full-game.md`.

## Layout of Proggy

The traced disassembly (`proggy.s`) confirms these code ranges. The tracer
finds 89,924 bytes of code: 62,620 bytes of game code and 27,304 bytes of
music player code.

| Address range   | Contents                                                                                          |
| --------------- | ------------------------------------------------------------------------------------------------- |
| &825C – &176D4  | Game code. The entry point is &825C.                                                              |
| &176D4 – &49E70 | Data: the game's workspace (r12 = &17704), with its texts, pictures and maths tables (see below). |
| &49E70 – &5353C | The embedded music player module and its tables (see below).                                      |
| &5353C – end    | Data: the player's workspace, then the music and samples.                                         |

### The game's data

The game addresses all of its data from r12 = &17704. `names.txt` names
each field (`ws` lines, offsets from r12). In order:

| Offset from r12 | Contents                                                                                               |
| --------------- | ------------------------------------------------------------------------------------------------------ |
| &0 – &2A0       | Variables: game state, controls, score, camera and view.                                               |
| &2A4 – &CC0     | Object lists (`objects`, `enemies`, `rocks`, `debris`, `active`), the camera ring and the spawn table. |
| &CC8 – &1CF0    | Sprite offsets and the shades of the 28 face colours.                                                  |
| &1CF0 – &4FC0   | The face store for the depth sort, the stars and the dust.                                             |
| &4FC0 – &57C0   | The music player's stack.                                                                              |
| &57C0 – &5C8C   | Texts, each line &FF-terminated.                                                                       |
| &5C8C – &12650  | Sprites, the font, icons and pictures (HUD, title, menu).                                              |
| &1275C – &32768 | Maths tables: sine, arcsine, reciprocal and square root, in the game's packed floats.                  |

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

| Picture                                                              | Format                | Size                                        |
| -------------------------------------------------------------------- | --------------------- | ------------------------------------------- |
| `hud_top`, `hud_top_left`, `hud_left`, `hud_top_right`, `hud_bottom` | plain                 | 152 x 29, 84 x 15, 12 x 19, 12 x 45, 64 x 4 |
| `hud_gauge_l`, `hud_gauge_r`                                         | masked                | 32 x 27, 28 x 27                            |
| `game_over_picture`, `level_picture`                                 | masked                | 108 x 12, 60 x 12                           |
| `acorn_picture`, `rtfm_picture`, `keys_picture`, `mouse_picture`     | masked                | 16 x 16 (keys 32 x 16)                      |
| `title_logo`, `title_band`, `title_ship`                             | masked, plain, masked | 88 x 46, 92 x 40, 64 x 46                   |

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

**Numbers.** See "Floating point" in `code.md`: a value is two words (m, e), m
x 2^-e. The maths tables pack a float in one word: the exponent in the top
byte and a signed 17-bit mantissa below it.

**Music.** See "The embedded music player" in `code.md` and `tools/tune2midi.py`.
