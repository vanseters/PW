# Pacific Warriors — native source port

A from-scratch reimplementation of **Beyond Pearl Harbor: Pacific Warriors** (InterActive Vision / ValuSoft, 2000)
for **macOS (Apple Silicon)** and **Windows 11**, built by reverse-engineering the original Win32/Direct3D 5 executable.

The port contains **no game assets**. It runs on the data from your own copy of the original CD, which it imports
directly from the disc image (`Pw.cue` + `Pw.bin`).

## Getting it running

### 1. Build (or download a CI build)

The included GitHub Actions workflow (`.github/workflows/build.yml`) builds all platforms automatically:
push this folder to a GitHub repository and download the artifacts from the **Actions** tab:

| Artifact | Contents |
|---|---|
| `PacificWarriors-macOS-arm64` | `PacificWarriors.app` (Apple Silicon, macOS 11+) |
| `PacificWarriors-Windows-x64` | `PacificWarriors.exe` (single file, SDL2 linked statically) |
| `PacificWarriors-Linux-x64` | bonus Linux build |

To build locally you need CMake ≥ 3.20 and a C++17 compiler; SDL2 is downloaded and built automatically.

```sh
# macOS (Apple Silicon) — needs Xcode command line tools
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64
cmake --build build -j
open build/PacificWarriors.app

# Windows 11 — Visual Studio 2022 (Desktop C++ workload) or the VS Build Tools
cmake -S . -B build -A x64
cmake --build build --config Release
build\Release\PacificWarriors.exe
```

### 2. Import your CD (first run)

Use any one of these:

* **Choose it**: start the game, click **Choose CD image…** and select `Pw.cue` (or `Pw.bin`; keep both in one folder).
  A progress bar shows while it unpacks.
* **Drag and drop**: drag `Pw.cue` onto the game window or the app icon.
* **Side by side**: put `Pw.cue` + `Pw.bin` next to `PacificWarriors.exe` (Windows) or next to `PacificWarriors.app` (macOS) and start the game.
* **Command line**: `PacificWarriors --import /path/to/Pw.cue [output-folder]`

The importer reads the disc image directly: ISO 9660 data track → the original installer's compressed archive
(a modified Deflate, decoded natively) → all 101 game files, byte-identical, plus the 7 CD-audio music tracks as WAV.
It takes a few seconds. Data goes to the per-user folder:

* macOS: `~/Library/Application Support/InterActive Vision/Pacific Warriors/data`
* Windows: `%APPDATA%\InterActive Vision\Pacific Warriors\data`

**Intro movie**: the original `pw.avi` is Intel Indeo 5, which no modern OS can decode. Put the supplied
`intro.pwv` next to `Pw.cue` before importing (or copy it into the data folder later). You can also regenerate it
yourself with `tools/make_intro.py` (needs ffmpeg once).

You can also point the game at an existing installation folder: `PacificWarriors --data <folder>`.

### Ready-made downloads

Every push to `main` rebuilds the **Releases → "Pacific Warriors (latest build)"** page with two files:
`PacificWarriors-Mac.dmg` (Apple Silicon) and `PacificWarriors-Windows.exe` (portable, nothing to install), plus
step-by-step install notes. The builds aren't signed with a paid Apple/Microsoft certificate, so the first launch needs
one extra click: on macOS, **System Settings → Privacy & Security → Open Anyway**; on Windows, **More info → Run anyway**.

## Controls (defaults from the original `CONFIGS\KEYS.DAT`, remappable in Options → Control options)

| Action | Key |
|---|---|
| Nose down / up | ↑ / ↓ (the original's inverted-stick layout) |
| Bank left / right | ← / → |
| Speed up / down | A / Z |
| Fire main weapons (primary + secondary) | Shift |
| Fire special weapon | Alt (⌥ Option on Mac) |
| Cycle primary / secondary weapon | Q / W |
| Select rocket / torpedo / pulse bomb / cluster missiles | 1 / 2 / 3 / 4 |
| Cameras: rear, far rear 1, far rear 2, top, trace | Numpad 5, 6, 4, 8, 0 |
| Pause / recall briefing / screenshot | F12 / F10 / F4 |
| In-game menu | Esc |
| Toggle fullscreen | Alt+Enter |

Mouse (move + left/right buttons) and game controllers (left stick, triggers for speed, A/B or shoulders to fire)
work too. `--fullscreen` starts in fullscreen.

## How faithful is it?

Recovered from the original binary and reproduced exactly:

* **All data formats**: `Pw.dat` archive, `PW.Q` terrain database (texture quadtrees + 129×129 heightmaps), BSP models,
  PCX/BMP textures, font, level files, zone scripts, entity/collision/sound/weather lists.
* **World**: 13×13 tile grid of 8192-unit tiles (64 units per height cell), heightmap orientation, quadtree terrain
  texturing, weather presets (fog, sky, sun, lens flares, lightning/rain), 60° horizontal FOV, near 1 / far 10000.
* **Simulation timing**: fixed 32 ms tick with `think(dt = 1/30)`, as in the original main loop.
* **Rendering pipeline**: the five Direct3D blend modes the game uses (opaque, soft-additive, negative, additive, alpha).
* **HUD**: every panel, label, frame and digit glyph is blitted from the original atlases at the original coordinates.
* **Menus**: the original 3D button meshes, menu tree, item spacing and "pop-out" animation of the selected item.
* **Level flow**: concurrent script zones, flags, enemy counters, spawn `number`/`delay`, waypoint `patrol`/`move`/`scout`
  procedures, objectives, messages, weather changes, carrier take-off / automatic landing, boss stages, theme unlocking.
* **Music**: the original CD track mapping (themes 1–5 → tracks 2–6).
* **Player flight model structure**: heading/pitch accumulators scaled by the plane's `steering`, bank decay
  (×0.9 / ×0.99 per tick), ±0.1 speed steps between the plane's min/max speed, dive boost (+0.07/tick up to 3),
  stall nose-drop, wing-tip ground scraping, energy decay above 100, death → explosion + 10 debris → respawn 100 units
  above the crash site after 200 ticks.

Reimplemented from the data, the manual and partial disassembly (behaviour matches in kind; exact numbers may differ):

* Enemy aircraft AI (patrol/scout/attack decisions), turret tracking, ships and vehicles.
* Player weapon fire rates/damage per power-up level, special weapons.
* The five bosses: built from the original boss part meshes; placement and attack patterns are approximations.
* Pilot speech: the original level speech sets are played as combat chatter (the triggering rules weren't fully traced).
* Menu music track choice and the exact chase-camera offsets.

Not included: multiplayer (TCP/IP DirectPlay).

## Repository layout

```
src/        engine and game (C++17, SDL2, OpenGL 3.3 core)
res/        Windows resource / macOS Info.plist
tools/      make_intro.py (intro video converter), bsp.py (model format reference)
docs/       REVERSE_ENGINEERING.md — formats, addresses and findings
shim/       minimal SDL declarations used only for headless development builds (not used by CMake by default)
```
