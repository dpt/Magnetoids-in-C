# Magnetoids in C

[![C](https://github.com/dpt/Magnetoids-in-C/actions/workflows/c.yml/badge.svg)](https://github.com/dpt/Magnetoids-in-C/actions/workflows/c.yml)

A reverse engineering of _Magnetoids_ (Oregan Developments, 1994), the
Acorn Archimedes 3D game in the style of Asteroids, and a port of it to
portable C99. A small SDL3 host runs it on modern machines. The code and
game design are by Frank Föhl, the music by Thomas "Avatar" Mohr and some
of the graphics by David Flynn.

| ![The title screen, with the logo and credits](docs/images/title.png) | ![The variations menu, with the choice of ship](docs/images/menu.png) |
| ![The ship from behind, with an asteroid ahead](docs/images/asteroid.png) | ![The ship banking past a large asteroid](docs/images/banking.png) |

_The full game running in the port._

The project has two goals:

1. **Teach.** Every routine of the original is disassembled, named and
   commented. The documents explain what the code does, how the data is
   laid out and how the game uses RISC OS and the hardware.
2. **Port.** The C translates the original routine by routine, from that
   documentation. It keeps the original's own floating point and
   addresses, so the game plays as it did on the Archimedes.

The port runs **either the 1994 demo or the full game**. Give it the
demo's `Proggy` or the full game's `Maincode` and it runs that game.

**No game data is included.** You need your own copy of the demo or the
full game. The port loads the original's files at run time.

## The game files

| Game      | Application | File the port needs        | Load address |
| --------- | ----------- | -------------------------- | ------------ |
| Demo      | `!MGNTOIDS` | `Proggy` (512 KB)          | &825C        |
| Full game | `!Mgntoids` | `Maincode` (621,992 bytes) | &A000        |

The port tells the two apart by the file's size. RISC OS file type
suffixes on the name, such as `Maincode,a000-a000`, are fine.

The full game is the demo's program with additions: no time limit, 20
levels instead of 3, new enemies and models, a high-score table with name
entry, power-ups that time out, a cheat code and more music. See
`docs/full-game.md`.

The demo's `!Help` file says that the demo is public domain. You may pass
it on only if all of its files are present and unchanged.

## Building

You need a C99 compiler, CMake 3.20 or later and, for the host, SDL3.

```sh
cmake -B build
cmake --build build
ctest --test-dir build
```

This builds the `magnetoids` host and the tests. Without SDL3 it builds
only the engine and the tests. The tests that run the game need your own
files in the source folder: the demo's `Proggy` as `proggy.bin` and the
full game's `Maincode` as `full/maincode.bin`. CTest skips each test
whose file is missing.

If SDL3 is installed in a non-standard location, pass the directory
containing `SDL3Config.cmake` when configuring. For example, with the
SDL3 Windows development package unpacked to `C:/SDL3`:

```sh
cmake -B build -DSDL3_DIR="C:/SDL3/cmake"
```

Multi-config generators such as Visual Studio place the executable under
`build/<Config>`, and CTest needs the configuration:
`ctest --test-dir build -C Debug`.

### For the web

Each push to `main` publishes the web build at
<https://dpt.github.io/Magnetoids-in-C/>. To build it yourself, with
[Emscripten](https://emscripten.org/) installed:

```sh
emcmake cmake -B build/web -DCMAKE_BUILD_TYPE=Release
cmake --build build/web
ctest --test-dir build/web
python3 -m http.server -d build/web
```

Then open <http://localhost:8000/magnetoids.html> and choose your own
`Proggy` or `Maincode`. The file stays in the browser. The first build
downloads SDL3 and builds it. To host the game, copy `magnetoids.html`,
`magnetoids.js` and `magnetoids.wasm`: any web server will do. The tests
run in Node.

## Running

```sh
./build/magnetoids path/to/!MGNTOIDS/Proggy    # the demo
./build/magnetoids path/to/!Mgntoids/Maincode  # the full game
```

Add `--mute` before the path to play without sound. Add `--cheat` to turn
on the full game's own cheat without typing its code: during play, Page Up
skips to the next level and Page Down goes back one. Add `--level N` to
start each game on level N: 1 to 3 in the demo, 1 to 999 in the full game
(the levels repeat after 20).

With Visual Studio, build and run it from Command Prompt using the
selected configuration directory (here, `Debug`):

```cmd
cmake --build build --config Debug
build\Debug\magnetoids.exe "path\to\!Mgntoids\Maincode"
```

The window shows the 320 × 256 mode 13 screen at twice its size, and can
be resized. Click in the window to capture the mouse; switching to another
window lets it go. Escape quits from the title
screen.

### Controls

Space on the title screen opens the variations menu. There, the cursor
keys choose the ship, the controls, the sensitivity and the
auto-centring. Fire starts a game.

|                  | Keyboard A | Keyboard B | Mouse            |
| ---------------- | ---------- | ---------- | ---------------- |
| Turn left, right | Z X        | , .        | Move left, right |
| Nose up, down    | / '        | X S        | Move up, down    |
| Thrust           | Space      | Space      | Left button      |
| Fire lasers      | Return     | A          | Right button     |
| Fire missile     | Shift      | /          | Middle button    |

One ship yaws to turn and the other rolls. During play, Cursor Up and
Down move the camera, F1 pauses (Space to go on) and Escape ends the game.

## Layout

| Path                                       | Contents                                                                                               |
| ------------------------------------------ | ------------------------------------------------------------------------------------------------------ |
| `include/`, `libraries/Magnetoids/Engine/` | The engine: the game code (`Main.c`), the RISC OS calls (`Os.c`) and the music player (`DSymphony.c`). |
| `apps/sdl3/`                               | The SDL3 host.                                                                                         |
| `tests/`                                   | Unit tests and headless runs of each game.                                                             |
| `tools/`                                   | The tracing ARM disassembler and tools that write the pictures, models and music.                      |
| `names.txt`, `seeds.txt`                   | Names, comments and entry points for the demo's listing; `full/` holds the same for the full game.     |
| `ghidra/`                                  | Scripts for the Ghidra decompiler output.                                                              |

The documents:

| Document            | Contents                                                                                                      |
| ------------------- | ------------------------------------------------------------------------------------------------------------- |
| `docs/formats.md`   | The demo's files, the layout of `Proggy` and the data formats: screen, pictures, sprites, font, 3D objects.   |
| `docs/code.md`      | The original code: start-up, the main loop, controls, floating point, the music player and the RISC OS calls. |
| `docs/full-game.md` | How the full game differs from the demo.                                                                      |
| `docs/port.md`      | How the C port is laid out and each place where it differs from the original.                                 |
| `docs/tools.md`     | How to make the annotated listings and the decompiler output again.                                           |

## Status

All of both games' code is disassembled and commented: every instruction
is under a comment, and every workspace field but one in the full game
is named. All
of the game code and the music player are translated, and the port plays
the demo and the full game with sound.

## Licence

The reverse engineering, documentation and port are under the MIT
licence. See `LICENSE`. The licence does not cover the original
Magnetoids game or anything made from it, including the screenshots above.
Apart from the screenshots, none of that is in this repository.
