# Player movement demo

A browser sandbox for dialling in first person movement: walk, sprint, crouch and jump through a graybox test level. No weapons, enemies or art. Its only job is to make movement feel weighted and believable, and to keep every number tunable while it runs.

Once this folder is on the `main` branch, the demo is served at `https://cyberdinamical.github.io/fps-demo/`.

## How it is built

| Layer | Where | What it does |
| --- | --- | --- |
| Simulation | `engine/sim/` (C++20) | Jolt Physics 5.7.0 world, the test level, and the player controller on Jolt's `CharacterVirtual`. Fixed 60 Hz steps, driven only by input commands. |
| C interface | `engine/api/sim_api.cpp` | Flat functions the browser calls on the WebAssembly build. |
| View | `web/main.js` | Keyboard and mouse, three.js drawing, camera feel, readout and tuning panel. |

The simulation never touches a window, a clock or a renderer. That is deliberate: the same C++ is compiled to WebAssembly for this page, runs as headless tests on a desktop compiler, and can sit under a native Windows renderer later without changes. Jolt is built with its cross-platform deterministic mode, and the browser build and the native build end a scripted 40 second run at exactly the same position.

Files in `web/`:

- `sim.js`, `sim.wasm`: the compiled simulation. Built from `engine/`, committed because the site has no build step.
- `lib/three.module.js`, `lib/three.core.js`: three.js 0.188.0 (MIT), used only for drawing.

## Controls

| Key | Action |
| --- | --- |
| W A S D, mouse | Move and look |
| Shift | Sprint: forward only, drains stamina |
| Space | Jump |
| C (hold) | Crouch |
| X (hold) | Slow walk |
| 1 to 8, 0 | Jump to a test area, or back to the start |
| T, G, B | Third person view, debug arrows, head bob |
| R, P | Record a run, play it back |
| Esc | Pause and open the tuning panel |

## Test level

| Key | Area | What it tests |
| --- | --- | --- |
| 1 | Sprint lane, 50 m with a marker every 5 m | Top speeds, acceleration, stopping distance |
| 2 | Stair bank, 0.15 to 0.50 m steps | Step-up limit and camera smoothness |
| 3 | Ramp row, 15° to 60° | Slope limit and sliding |
| 4 | Low tunnel, 1.3 m ceiling | Crouch and blocked stand-up |
| 5 | Gap line (1 to 4 m) and ledges (0.5 to 3 m) | Jump distance, air control, landing response |
| 6 | Slalom | Direction changes and wall sliding |
| 7 | Lift and sideways mover | Riding moving ground |
| 8 | Crates of 10, 50 and 500 kg | Pushing loose objects |

## Starting values

These sit between Call of Duty (fast, forgiving) and a military simulation (slow, heavy). All of them, and a few more, can be changed live in the tuning panel; the single source is `engine/sim/Config.h`.

| Value | Start at |
| --- | --- |
| Slow walk / jog / sprint / crouch walk | 1.5 / 3.8 / 6.0 / 1.8 m/s |
| Time to reach jog speed, to stop from jog | 0.25 s, 0.20 s |
| Jump height | 0.50 m at 9.81 m/s² gravity |
| Air control | 20% of ground acceleration |
| Stance change | 0.30 s |
| Maximum step height, walkable slope | 0.40 m, 45° |
| Sprint stamina | 8 s to drain, 5 s to recover |
| Capsule | 1.80 m standing, 1.20 m crouched, 0.30 m radius |
| Push force on loose objects | 400 N |

## Rebuilding

Only needed after changing anything under `engine/`.

Headless movement checks on a desktop compiler (CMake 3.24+, a C++20 compiler; Jolt is downloaded automatically):

```sh
cd fps-demo/engine
cmake -S . -B build/native -DCMAKE_BUILD_TYPE=Release
cmake --build build/native
./build/native/movement_tests
```

Browser module (also needs Ninja and an activated [Emscripten SDK](https://emscripten.org/docs/getting_started/downloads.html)):

```sh
cd fps-demo/engine
./build-web.sh
```

To try the page locally, serve the repository root with any static file server, for example `python3 -m http.server`, and open `http://localhost:8000/fps-demo/`. Opening `index.html` straight from disk does not work, because browsers refuse to load WebAssembly from `file://` pages.

## Not in this demo yet

Prone, leaning, sliding, mantling and vaulting, ladders, swimming, fall damage, gamepad input, and a physics body for the player that ray casts can hit. They build on this base once the core feel is settled.
