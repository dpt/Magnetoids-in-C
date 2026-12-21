# Plan: run at any fixed FPS, same gameplay speed (interpolated frames)

## The problem
- One logic tick draws one frame. `frame_end` paces ticks by 50 Hz vsyncs: 25 ticks a second (about 16.7 in game_state 2).
- Gameplay speed is ticks a second, so keep the ticks as they are. Draw extra frames between ticks.

## Approach: a fixed logic rate and a render-only pass at the display rate
- Keep the logic exactly as the original. `frame_end` still waits on the emulated 50 Hz vsync clock.
- Add `fps` to `magnetoids_host_t`, or as a `magnetoids_run` argument. 0 means the original behaviour.
- At the start of each tick, snapshot each live object's position, its matrix and `rel_pos`. Snapshot the camera matrix, `view_y` and `view_z` too.
- In `os_byte` &13, while waiting for the next 50 Hz vsync, render a frame at each display deadline:
  - Set t from the elapsed time since the last tick, divided by the tick length (clamp to 0 to 1).
  - Swap in the state interpolated between the snapshot and now: lerp positions, lerp then renormalise matrix rows, same for the camera.
  - Into a third, off-screen bank: clear, `stars`, `dust`, then `object_draw` for each active object, `draw_scene`, then the HUD as it is.
  - Restore the real state. Present that bank.
- The render-only pass uses the existing draw routines. It must not run their logic side effects:
  - `object_draw` removes far power-ups. Add a `render_only` flag that skips the removal.
  - The flash index, the rng and the message timers are only read, never stepped.
- Objects born this tick have no snapshot: draw them at their current state. Objects that died: skip them.
- Sound stays on `dsym_pump` per vsync. It does not change.

## Risks to check first
- Wrap-around: if positions wrap at the world's edge, a lerp across the wrap jumps. Take the shortest delta.
- Packed floats (`Float.h`): interpolate in that format with its helpers, or convert to fixed point and back.
- The face store and the per-object vertex arrays are shared scratch. The real tick rebuilds them, so overwriting them is safe. Confirm.
- Teaching goal: keep it out of the transcribed routines. Put it in a new `Interp.c`, with only a flag added to `object_draw`.

## Alternative (not recommended)
- Run the logic at N Hz and scale every per-frame constant by 25/N: timers, decays (&EB/256), thrust, spawn intervals, rng steps.
- There are hundreds of these. It breaks fidelity and determinism, and the tests no longer replay.

## Check
- New `tests/InterpTest.c`: with t = 1 the render pass gives pixels identical to the real frame. With t = 0 it gives the previous frame.
- `PlayTest`, `DroneTest`, `SoundTest` pass unchanged with fps = 0.
- Manual: at `--fps 60` and `--fps 144`, check that the level-start message lasts the same time as at the default.

## Files
- `include/Magnetoids/Magnetoids.h` (fps), `Engine/Os.c` (&13 render loop), new `Engine/Interp.c`.
- `Engine/Main.c`: export the draw routines and add the `render_only` flag. `apps/sdl3/Main.c`: `--fps`. `README.md`.
