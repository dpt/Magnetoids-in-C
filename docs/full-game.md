# The full game

How the full game differs from the demo, and how its listing is made.

The full game is in `original/full/!Mgntoids`:

| File       | Size      | What it is                                                              |
| ---------- | --------- | ----------------------------------------------------------------------- |
| `!Run`     | 58 B      | Obey file. Runs `Loader`, asks for a 648K WimpSlot and runs `MainCode`. |
| `!Sprites` | 864 B     | Filer icon.                                                             |
| `Loader`   | 219 B     | Utility (&FFC), position independent.                                   |
| `Maincode` | 621,992 B | Game code and data. Load and execution address &A000.                   |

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

  | Type    | Strength   | Points      | First level | What it is                                                                                                                                                |
  | ------- | ---------- | ----------- | ----------- | --------------------------------------------------------------------------------------------------------------------------------------------------------- |
  | 0, 1, 2 | 20, 30, 20 | 70, 150, 70 | 1, 4, -     | fighters, as in the demo (2 is never spawned)                                                                                                             |
  | 3       | 45         | 170         | 8           | probably the sniper: keeps its distance and fires                                                                                                         |
  | 4       | &1001E     | 4500        | 14          | probably the space station: arrives 32768 away with its four type 5 escorts; each escort destroyed takes &4000, so it can only die once all four are gone |
  | 5       | 300        | 250         | 14          | probably the moid guns: the station's escorts                                                                                                             |
  | 6       | 1000       | 5000        | 7           | the magnetoid: lays rocks                                                                                                                                 |
  | 7       | 300        | 1000        | 11          | launches a type 8 every 130 frames                                                                                                                        |
  | 8       | 20         | 70          | -           | the fighter that type 7 launches                                                                                                                          |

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

## The full game's listing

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
