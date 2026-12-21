# Reverse-engineering tools

The tools that make the listings and the decompiler output, and the
state of that output.

## Files

| Path                       | What it is                                                                                                                                                                                                                                                                            |
| -------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `proggy.s`                 | The annotated disassembly listing of `Proggy`. This is the main reference.                                                                                                                                                                                                            |
| `tools/disarm.py`          | The ARM2/ARM3 tracing disassembler that makes `proggy.s`.                                                                                                                                                                                                                             |
| `names.txt`                | Names and comments for the listing: workspace fields, routine labels, block comments and float macros.                                                                                                                                                                                |
| `seeds.txt`                | Extra entry points, data tables and patch slots for `disarm.py`. Each entry has a comment that gives the evidence for it.                                                                                                                                                             |
| `untraced.txt`             | Runs of untraced words that look like code. It is empty when the trace is complete.                                                                                                                                                                                                   |
| `tools/coverage.py`        | Measures how much of `proggy.s` is documented: named workspace fields and commented code.                                                                                                                                                                                             |
| `tools/pics2png.py`        | Writes the pictures, sprites and font from `proggy.bin` as PNG files (`pics2png.py proggy.bin pics`); `--full` reads the full game's `Maincode`. It checks each picture's header against the size of its field, so it also tests the formats in `formats.md`. Git ignores `*.png`.    |
| `tools/models2png.py`      | Draws each distinct 3D model in the object table, flat-shaded from the front and from behind, with the game's colours (`models2png.py proggy.bin models`, or `--full`). Git ignores `*.png`.                                                                                          |
| `tools/ws2h.py`            | Writes the workspace fields in `names.txt` and `full/names.txt` as `Workspace.h` and `Workspace.c` in `libraries/Magnetoids/Engine` for the C port: `python3 tools/ws2h.py names.txt full/names.txt libraries/Magnetoids/Engine`. Run it again after a change to the `ws` lines.      |
| `tools/port_names.py`      | Moves the names and seeds of the demo to the full game (see `full-game.md`).                                                                                                                                                                                                          |
| `tools/tune2midi.py`       | Writes the tune from `proggy.bin` as a MIDI file (`tune2midi.py proggy.bin title.mid`), one track per instrument; `--full` reads the full game's `Maincode`. Notes, volumes, speed and tempo only: no slides or vibrato. The output holds the original music, so git ignores `*.mid`. |
| `proggy.c`                 | Ghidra decompiler output for `Proggy`: 93 functions, about 72,000 lines.                                                                                                                                                                                                              |
| `loadcode.c`               | Ghidra decompiler output for `LoadCode`.                                                                                                                                                                                                                                              |
| `ghidra/DecompileAll.java` | Headless Ghidra script. It disassembles from the entry point and from a list of start addresses, then decompiles each function.                                                                                                                                                       |
| `ghidra/seeds.txt`         | Function start addresses: BL targets, `STMFD sp!,{...,lr}` prologues and the code after a return.                                                                                                                                                                                     |
| `ghidra/proj*/`            | Ghidra projects.                                                                                                                                                                                                                                                                      |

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

| Kind                | Meaning                                                       |
| ------------------- | ------------------------------------------------------------- |
| `code`, `func`      | Start tracing here (`func` gives a `sub_` label).             |
| `data`              | COUNT words of data. The tracer does not decode them.         |
| `jumptable N`       | N branch words. Each one is traced.                           |
| `ptrtable N`        | N words that are addresses of code.                           |
| `patch N STRIDE BY` | N patch slots, STRIDE bytes apart, written by the code at BY. |
| `stop`              | End a walk here.                                              |

Each line of `names.txt` is a keyword and its arguments:

| Keyword                            | Meaning                                                                                     |
| ---------------------------------- | ------------------------------------------------------------------------------------------- |
| `workspace BASE FROM TO`           | r12 holds BASE in the code from FROM to TO.                                                 |
| `ws OFFSET SIZE NAME`              | A workspace field. Shown as `ws.NAME`; its address as `&ws.NAME`.                           |
| `label ADDR NAME`                  | Name an address.                                                                            |
| `note ADDR TEXT`                   | A comment at the end of the line.                                                           |
| `\| ADDR TEXT`                     | A comment line above the address. Repeat it for more lines.                                 |
| `callnames ADDR rN PREFIX A,B,...` | A BL to ADDR picks an operation by the value in rN; the listing names each call `PREFIX_X`. |
| `macro NAME ADDR N TEXT`           | The N words at ADDR are an inlined sequence. Every copy is marked.                          |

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
