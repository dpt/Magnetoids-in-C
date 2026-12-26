# The C port

How the C port is laid out, what it translates and where it differs
from the original.

The port follows the layout and conventions of the author's
[Chase H.Q. in C](https://github.com/dpt/ChaseHQ):

| Path                                                     | What it is                                                                                                                                                                                                                                                                                                                                                         |
| -------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `include/Magnetoids/Magnetoids.h`                        | The public interface: create, run and destroy the game; the host's services.                                                                                                                                                                                                                                                                                       |
| `libraries/Magnetoids/Engine/Main.c`                     | The game code, translated routine by routine in address order. Its notes give the conventions.                                                                                                                                                                                                                                                                     |
| `libraries/Magnetoids/Engine/Os.c`                       | The RISC OS calls that the game makes (VDU 22, OS_Byte, OS_Word, OS_ReadVduVariables), on top of the host.                                                                                                                                                                                                                                                         |
| `libraries/Magnetoids/Engine/DSymphony.c`                | The embedded music player (&49E70): the SWIs, the song and effects, and a stereo mixer.                                                                                                                                                                                                                                                                            |
| `libraries/Magnetoids/Engine/Memory.h`                   | Loads and stores at the original ARM addresses.                                                                                                                                                                                                                                                                                                                    |
| `libraries/Magnetoids/Engine/Float.h`                    | The software floating point (one function for each inlined macro) and ARM shift semantics.                                                                                                                                                                                                                                                                         |
| `libraries/Magnetoids/Engine/Workspace.h`, `Workspace.c` | The workspace field offsets of each game, made by `tools/ws2h.py`.                                                                                                                                                                                                                                                                                                 |
| `apps/sdl3/Main.c`                                       | The SDL3 host.                                                                                                                                                                                                                                                                                                                                                     |
| `apps/sdl3/shell.html`                                   | The web page for the Emscripten build.                                                                                                                                                                                                                                                                                                                             |
| `tests/FloatTest.c`                                      | Checks the floating point against hand-worked results. Run `ctest --test-dir build`.                                                                                                                                                                                                                                                                               |
| `tests/SoundTest.c`                                      | Runs the title screen headless for 8 s of sound and checks the tune's levels, rate and pacing. CTest runs it twice: `SoundTest` with Proggy as `proggy.bin` in the repo root and `SoundTestFull` with Maincode as `full/maincode.bin`. Each is skipped when its file is missing.                                                                                   |
| `tests/PlayTest.c`                                       | Plays the full game headless: starts a game, flies with fire held, then ends it with a score of 50000 and types a name. Checks the lives, level and score while flying, the new high-score table and the name in it. It needs `full/maincode.bin`; CTest skips it otherwise.                                                                                       |
| `tests/DroneTest.c`                                      | Plays the full game headless through its new code: types the cheat, skips with Page Up to level 11, waits for a carrier (type 7) to launch a fighter (type 8), puts a drone power-up on the ship and checks that the drone flies with it, then ends the game and checks that the drone goes with the ship. It needs `full/maincode.bin`; CTest skips it otherwise. |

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

The SDL3 host also builds for the web with Emscripten. The game blocks in
`vsync`, which a web page must not do, so the build uses Asyncify: each
wait gives control back to the browser and the game then carries on from
the same place. There are no threads, so the server needs no special
headers. `apps/sdl3/shell.html` is the page. It writes the file that the
user chooses to Emscripten's in-memory file system and passes its path and
the options to `main`. When the game quits, the page loads again.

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
captures the mouse on a click, which steers the ship, and passes typed characters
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

## How the port differs from the original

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

**Options.** These change nothing unless the host asks for them.

- A new game can start on a level other than the first (`Main.c`,
  `play_start`).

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
