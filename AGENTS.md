# AGENTS.md

This file provides guidance to coding agents (Claude Code, Codex, etc.) when working with code in this repository.

## Overview

Reverse engineering of the Acorn Archimedes game Magnetoids (Oregan Developments, 1994) and a port of it to C99, with a one-file SDL3 host (`apps/sdl3/Main.c`) that runs the game through the services in `include/Magnetoids/Magnetoids.h`. The port runs either the 1994 demo (`Proggy`, loaded at &825C) or the full game (`Maincode`, loaded at &A000); it tells them apart by the file's size, and a layout chosen at load time gives each game's addresses and workspace offsets. The repository ships no original assets: the user's copies are `proggy.bin`, `loadcode.bin` and `full/maincode.bin` (gitignored), with the original discs in `original/` (gitignored). The annotated listings (`proggy.s`, `full/maincode.s`) are generated from `names.txt`/`seeds.txt` and `full/names.txt`/`full/seeds.txt` and are the main reference; the documents are in `docs/` (`formats.md`, `code.md`, `full-game.md`, `port.md`, `tools.md`).

## Build and test

- `cmake -B build && cmake --build build` builds `build/magnetoids`; `ctest --test-dir build` runs the tests. The game tests are skipped when `proggy.bin` or `full/maincode.bin` is missing.
- `tools/disarm.py` rebuilds the listings (see `docs/tools.md`). After changing `ws` lines in either `names.txt`, run `python3 tools/ws2h.py names.txt full/names.txt libraries/Magnetoids/Engine` to regenerate `Workspace.h`/`Workspace.c`; do not edit those two by hand.
- `full/names.txt` and `full/seeds.txt` are edited by hand now; running `tools/port_names.py` again overwrites them.

## Code style

The style follows DPTLib (`../DPTLib`).

- C99, `-Wall -Wextra -pedantic -fwrapv`. Allman brace style, 2-space indentation, no tabs, 80 columns (see `.clang-format`/`.editorconfig` — clang-format is the formatter of record, but the user runs it; never run clang-format yourself — hand-format edits).
- Declare variables at the top of each scope (pre-C99 style, even though the standard is C99), ordered by first use.
- File header comment format: a `/** Name.c ... */` block naming the file and the project "Magnetoids in C", as in the existing files.
- Section breaks within files use `/* ----- ... ----- */` rule comments.
- Translated routines keep the original's software floating point and ARM semantics, stay in address order and carry a comment with the original ARM address. Mark each place where the port does not do what the original does with a `Conv:` comment, and list it under "How the port differs from the original" in `docs/port.md`. Behaviour that looks wrong but is kept is noted as "quirk preserved" or "bug preserved".
- Edit `.c`/`.h` files with the Edit tool, never `sed -i` line-range splices — they corrupt the Allman/2-space layout and can't be verified without re-reading.
- After editing any `.c`/`.h` function prototype or definition, run `python3 ../DPTLib/tools/fmt/wrap_protos.py <file>`.
- Before committing any `.c`/`.h` changes, run `python3 ../DPTLib/tools/fmt/realign_decls.py <file>` (declaration-block alignment) and `python3 ../DPTLib/tools/fmt/balance_braces.py <file>` (if one branch of an `if`/`else` chain is braced, brace them all) alongside `wrap_protos.py` on the same files.

## Documentation

British English, no Oxford commas. Keep the README short; reverse-engineering detail belongs in `docs/`. Never commit original game data or anything generated from it (`.bin`, `.s`, decompiler output, PNG, MIDI). The one exception is the README's screenshots in `docs/images/`.

## Commit messages

Use [Conventional Commits](https://www.conventionalcommits.org/): `<type>[optional scope]: <description>`, e.g. `fix(hud): draw the lamps one row lower`. Common types: `feat`, `fix`, `docs`, `refactor`, `test`, `chore`, `ci`, `build`. Add a `!` before the colon (or a `BREAKING CHANGE:` footer) for breaking changes.

When the user says "commit": stage the relevant files and `git commit` with the message passed via repeated `-m` flags (subject, then body). Do **not** write a `COMMIT_MSG` / `COMMIT_MSG_TMP` file. Never `git push` unless explicitly asked.
