# Pacific Warriors: native source port

A from-scratch reimplementation of **Beyond Pearl Harbor: Pacific Warriors** (InterActive Vision / ValuSoft, 2000)
for modern **macOS (Apple Silicon)** and **Windows 10/11**, built by reverse-engineering the original
Win32 / Direct3D 5 executable.

The port contains **no game content**. It plays the graphics, sounds and music from **your own copy of the original
CD**, which it reads straight from a disc image (`Pw.cue` + `Pw.bin`).

## Play it

### What you need

* A Mac with Apple Silicon (M1 or newer) running macOS 11 Big Sur or later, **or** a 64-bit Windows 10/11 PC.
* Your copy of the original CD as a disc image: **`Pw.cue`** and **`Pw.bin`**, kept together in the same folder.

### Download and install

Get the latest version from the **[download page](https://github.com/vanseters/PW/releases/latest)**:

**Mac**
1. Download **PacificWarriors-Mac.dmg** and open it.
2. Drag **Pacific Warriors** onto the **Applications** folder, then open it from Applications.
3. The first time, macOS says it can't verify the app. Click **Done**, open **System Settings → Privacy & Security**,
   scroll down and click **Open Anyway** (enter your Mac password if asked). You only need to do this once.

**Windows**
1. Download **PacificWarriors-Windows.exe**. If your browser warns about it, choose **Keep**.
   Put it anywhere you like (e.g. the Desktop). There is nothing to install.
2. Double-click it. If a blue *"Windows protected your PC"* box appears, click **More info → Run anyway**.
   You only need to do this once.

These warnings appear because the builds aren't signed with a paid Apple or Microsoft developer certificate,
not because anything is wrong with them.

### First launch: import your CD

The game asks for your disc image once. Click **Choose CD image…** and select **`Pw.cue`** (choosing `Pw.bin` works
too). A progress bar fills while the game unpacks the CD, which takes up to a minute; then the game starts.
You can also drag `Pw.cue` onto the game window.

After that the disc image is no longer needed. Updating to a new version keeps your imported data, settings and
progress.

### Intro movie (optional)

The original intro movie uses an old video format (Intel Indeo 5) that modern computers can't play, so it isn't
shown unless you convert it once. If you have an `intro.pwv` file, put it next to `Pw.cue` before the first launch
and it's imported automatically. To make one yourself:

1. Install [Python 3](https://www.python.org/downloads/) and [ffmpeg](https://ffmpeg.org/download.html)
   (on a Mac with Homebrew: `brew install python ffmpeg`).
2. Launch the game once so your CD is imported.
3. Download [`tools/make_intro.py`](tools/make_intro.py) and run it with no arguments:
   `python3 make_intro.py` (on Windows: `py make_intro.py`). It finds the imported game data on its own and
   adds the intro.

## Controls

The defaults are the original game's; change them in **Options → Control options**.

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

The mouse (move + left/right buttons) and game controllers (left stick, triggers for speed, A/B or shoulder buttons
to fire) work too.

## Troubleshooting

* **Mac: "Pacific Warriors is damaged and can't be opened."** macOS says this about some downloaded apps that aren't
  signed with a paid certificate. Open **Terminal** and run `xattr -cr "/Applications/Pacific Warriors.app"`,
  then open the app again.
* **"That didn't work" when choosing the CD image.** Make sure `Pw.cue` and `Pw.bin` are in the same folder and that
  you chose the file from *Beyond Pearl Harbor: Pacific Warriors*.
* **Start over / re-import the CD.** Quit the game and delete the folder below, then launch the game again.
  It also holds your settings, progress and a log file (`pacific_warriors.log`) that's useful when reporting a problem.
  * Mac: `~/Library/Application Support/InterActive Vision/Pacific Warriors/`
    (in Finder: **Go → Go to Folder…** and paste the path)
  * Windows: `%APPDATA%\InterActive Vision\Pacific Warriors\` (paste into the File Explorer address bar)
* **Other problems:** open an issue on this repository and attach the log file.

## How faithful is it?

Recovered from the original binary and reproduced exactly:

* **All data formats**: `Pw.dat` archive, `PW.Q` terrain database (texture quadtrees + 129×129 heightmaps), BSP models,
  PCX/BMP textures, font, level files, zone scripts, entity/collision/sound/weather lists.
* **World**: 13×13 tile grid of 8192-unit tiles (64 units per height cell), heightmap orientation, quadtree terrain
  texturing, weather presets (fog, sky, sun, lens flares, lightning/rain), 60° horizontal FOV, near 1 / far 10000.
* **Simulation timing**: fixed 32 ms tick with `think(dt = 1/30)`, as in the original main loop.
* **Rendering pipeline**: the five Direct3D blend modes the game uses (opaque, soft-additive, negative, additive, alpha).
* **HUD**: every panel, label, frame and digit glyph is drawn from the original texture atlases at the original
  coordinates.
* **Menus**: the original 3D button meshes, menu tree, item spacing and "pop-out" animation of the selected item.
* **Level flow**: concurrent script zones, flags, enemy counters, spawn `number`/`delay`, waypoint `patrol`/`move`/`scout`
  procedures, objectives, messages, weather changes, carrier take-off / automatic landing, boss stages, theme unlocking.
* **Music**: the original CD track mapping (themes 1–5 → tracks 2–6).
* **Player flight model structure**: heading/pitch accumulators scaled by the plane's `steering`, bank decay
  (×0.9 / ×0.99 per tick), ±0.1 speed steps between the plane's min/max speed, dive boost (+0.07/tick up to 3),
  stall nose-drop, wing-tip ground scraping, energy decay above 100, death → explosion + 10 debris → respawn 100 units
  above the crash site after 200 ticks.

Reimplemented from the game data, the manual and partial disassembly (behaves the same way, but exact numbers may differ):

* Enemy aircraft AI (patrol/scout/attack decisions), turret tracking, ships and vehicles.
* Player weapon fire rates and damage per power-up level, special weapons.
* The five bosses: built from the original boss part meshes; placement and attack patterns are approximations.
* Pilot speech: the original level speech sets play as combat chatter (the exact triggering rules weren't fully traced).
* Menu music track choice and the exact chase-camera offsets.

Not included: multiplayer (TCP/IP via DirectPlay) and the non-English language versions.

## Building from source

You need CMake 3.20 or newer and a C++17 compiler. SDL2 is downloaded and built automatically.

```sh
# macOS (Apple Silicon): needs the Xcode command line tools (xcode-select --install)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64
cmake --build build -j
open build/PacificWarriors.app

# Windows: Visual Studio 2022 (Desktop development with C++) or the VS Build Tools
cmake -S . -B build -A x64
cmake --build build --config Release
build\Release\PacificWarriors.exe

# Linux: needs the SDL2 build dependencies (see .github/workflows/build.yml)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j
./build/PacificWarriors
```

Command-line options: `--fullscreen`, `--data <folder>` (use an existing installation of the original game instead of
an imported CD), `--import <Pw.cue> [output-folder]` (import without opening the game).

Every push to this repository is built for macOS, Windows and Linux by GitHub Actions
(`.github/workflows/build.yml`); pushes to `main` also update the [download page](https://github.com/vanseters/PW/releases/latest).

### Repository layout

```
src/        engine and game (C++17, SDL2, OpenGL 3.3 core)
res/        Windows resources, macOS Info.plist
tools/      make_intro.py (intro movie converter), bsp.py (model format reference)
docs/       REVERSE_ENGINEERING.md: file formats, addresses and findings
shim/       minimal SDL declarations for headless development builds (not used by default)
```

## License and legal

The source code in this repository is licensed under the **GNU General Public License v3.0** (see [LICENSE](LICENSE)).
SDL2 is used under the zlib license.

This is an unofficial fan project. It is not affiliated with or endorsed by InterActive Vision, ValuSoft or any
current rights holder. *Beyond Pearl Harbor* and *Pacific Warriors* are trademarks of their respective owners.
The repository and downloads contain no original game files; you need your own copy of the game to play.
