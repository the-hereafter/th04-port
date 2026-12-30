# th04-port

English | [简体中文](README_zh.md)

A port of *東方幻想郷 〜 Lotus Land Story* (TH04) for Windows and web browsers.

**Main** · [Windows x64 (ZIP)](https://github.com/the-hereafter/th04-port/releases/download/win64-6e9918f/th04-port-win64-6e9918f.zip) · [Web (ZIP)](https://github.com/the-hereafter/th04-port/releases/download/win64-6e9918f/th04-port-web-6e9918f.zip) · [Release notes and checksums](https://github.com/the-hereafter/th04-port/releases/tag/win64-6e9918f)

[PC-98 comparison tools and adaptation guide](tools/README.md#english) · [Automated builds](https://github.com/the-hereafter/th04-port/actions/workflows/build.yml?query=branch%3Amain)

Choose **Practice** on the title screen to start at a specific difficulty and boss phase, or **Replay** to watch a recorded stage. Select **Language** on the first **Option** page for Japanese, English, Simplified Chinese or Traditional Chinese.

This guide covers `main`.

The [Classic branch](https://github.com/the-hereafter/th04-port/tree/classic) uses the TH04 disassembly and reconstructed source code from [ReC98](https://github.com/nmlgc/ReC98) as references to reproduce the gameplay and visuals of the PC-98 original as closely as possible. Classic has been refactored twice and serves as a reference for further development. The Classic build does not include the language options or Windows save states described below.

**Classic** · [Windows x64 (ZIP)](https://github.com/the-hereafter/th04-port/releases/download/win64-4f0ba89/th04-port-win64-4f0ba89.zip) · [Web (ZIP)](https://github.com/the-hereafter/th04-port/releases/download/win64-4f0ba89/th04-port-web-4f0ba89.zip) · [Release notes and checksums](https://github.com/the-hereafter/th04-port/releases/tag/win64-4f0ba89)

## Run

Neither the repository nor the Windows package includes the original game data. You'll need these two files from your copy of TH04. Keep the original filenames.

- `東方幻想.郷`
- `幻想郷ED.DAT`

To look for the original game data, try searching for `东方幻想乡` or `TH04` on 莉莉云 or 东方云.

You can also include `MIKO.CFG` and `GENSOU.SCR` to import the original settings and high scores.

Both platforms also accept a ZIP of the game directory, a PC-98 HDI disk image or a ZIP containing a single HDI. Keep both required files in the same directory. ZIP entries must be stored or Deflate-compressed and unencrypted. HDI images must use FAT12 or FAT16. The ZIP and the HDI each have a 256 MiB limit. The game reads the original files without modifying them and keeps saves separately.

### Windows

If you're using a Windows x64 package from [Releases](https://github.com/the-hereafter/th04-port/releases), extract the whole ZIP to a writable directory. Put the game files in the included `GENSO` folder and run `th04-port.exe`. Leave both DLLs next to the executable.

Place one game ZIP or HDI in `GENSO`, or drop it onto `th04-port.exe`. Automatic discovery prefers loose game files. Use `--assets` to select a directory, ZIP or HDI explicitly.

```powershell
.\th04-port.exe --assets "C:\path\to\GENSO"
.\th04-port.exe --assets "C:\path\to\TH04.zip"
.\th04-port.exe --assets "C:\path\to\game.hdi"
```

Normal play opens only the game window. For diagnostic output, run `.\th04-port.exe --console` in PowerShell from the program directory, or append a space and `--console` to the target of a Windows shortcut. Exit from the game so progress can be saved. Comparison tools keep their existing pipes and redirected output.

### Browser

Select or drop the loose files, a ZIP or an HDI onto the game page, then start the game. Your browser stores the files and your progress locally. Return using the same browser profile and address, including the port number. Clearing site data also removes your saves. See the [browser guide](docs/web.md) for details.

On Windows, set `TH04_PC98_FONT` to the path of a 2048×2048 PC-98 font BMP to use it for Japanese text.

## Practice and replays

The About screen has a keyboard shortcut hinted at by the Stage 3 theme. It unlocks Extra and all practice stages without marking any run as cleared.

### Practice a phase

1. Choose **Practice**. Use up/down to select a stage and left/right to change difficulty. Extra has a fixed difficulty; switching back restores your selection.
2. Start at the beginning of a stage or jump to a midboss or boss phase. Stages 5 and 6 have no midboss, so the shortcuts jump to the first ripple waves and the first armored fairy respectively. Adjust lives, bombs, power and Dream before starting. Dream ranges from 0 to 7 and defaults to 0.
3. In **F12 → UI Style**, set the health bar, original bar info and countdown units. Use Up or Down to select the page heading, then Left or Right to switch pages. Press `I` for inputs, timing and HP details, including individual bars for Marisa’s orbs in stage 4 and Yuuka’s crosses in stage 6.

In Practice, **MISS counts hits**, even if a deathbomb saves the life. A successful deathbomb does not trigger automatic retry. Kurumi’s pre-dialogue shot follows the original difficulty and timing rules.

### Save states (Windows only)

On the title screen, open **Option → Main → Save states** and press Left or Right. This setting is off by default. Turning it on assigns the keys below and moves the thprac tools to `Ctrl + F1` through `Ctrl + F7`. Turning it off restores the original keys and keeps your saved states. The browser version always uses the original thprac keys.

Save before a difficult pattern, then reload to try another route and compare scores. Saving works during story, Extra and Practice stages, including while paused.

| Key | Action |
|---|---|
| `F2` | Save to the selected slot, replacing its previous state |
| `F4` | Load from the title screen or during a stage and resume control |
| `F6` / `F7` | Select the previous or next slot and show the stage, frame and score |

There are ten slots (0–9). The game starts with slot 0 selected. Windows stores `th04_slot0.state` through `th04_slot9.state` alongside the configuration.

You can load at any score. Loading restores your score and live assists. **Story and Extra runs can still enter the high score table after loading.** At the end of a run, a positive score that ties or beats tenth place for that character and difficulty qualifies. Story mode requires Turbo. Extra works at either speed. Practice runs and runs with live assists do not qualify.

Saving alone does not affect eligibility. After loading, the run cannot register clears, unlock stages or save a replay. Disable assists and start a new run to record again.

The game reconstructs progress from the stage's starting conditions and recorded inputs. Later saves can take longer to load. Music restarts at the beginning of the current track. Use the same build when possible, since gameplay changes can invalidate older states. Saving is unavailable during the stage logo, continue menu, demos and replay playback.

### Record and play back

Older `.rpy` files play using the current game rules and may desync. If that happens, use the version that recorded them.

Press `Esc` during a story run to resume, restart, save a replay and quit, or quit without saving. Open **Replay** from the title screen or press `R`. Use left/right to switch columns and up/down to pick a recording. Confirm with `Z` or `Enter`, then choose a recorded stage.

**Continuing or enabling a live assist disables replay saving and export for the rest of the run.** Turn off assists and start a new run to record again. Viewing the detailed stats or opening the assist panel alone does not affect recording. Story replays reset Dream at each stage, like live play. Practice replays retain their preset.

**Option → Main → Short taps** is on by default. A keyboard tap between two gameplay ticks counts for one tick. This covers arrows, diagonal keypad keys, Shift, Z/Space and X. Multiple taps of the same key within a tick count once. Replays use the recorded input regardless of this setting.

## Display and sound

Press `Tab` in **Option** to switch pages. Menus, dialogue, endings and Music Room text use the selected language. The score panel retains its Japanese labels. See [localization notes](docs/localization.md) for runtime fonts and language settings.

| Display option | Default | Behavior |
|---|---|---|
| Focus point | Off | Choose Off, Red or Green. Hold `Shift` to show it or enable Always show hitbox in F12 |
| Hitboxes | Off | Show just the player’s hitbox or all collision overlays |
| Smoothing | Off | Interpolates movement and background scrolling between ticks while keeping sprite edges sharp |
| Flashes | Normal | Reduced mode blends white flashes and scattered sparks at 50% opacity. Bomb portraits, shot impacts and invincibility cues retain their original appearance |
| Stage Intro | On | Turn off to skip stage title transitions and start the stage music immediately |
| Aspect ratio | 16:10 | Windows and Web show the full 640×400 game area with the 40-row margins removed. Also supports 4:3, 16:9 and stretch to fill |

Adjust music and effects independently on the Sound page. Selecting FM or Beep plays a short preview. Turning effects off preserves the volume setting. The Music Room shares the same music source and has clickable `F4` and `F5` controls at the bottom.

### Optional Akyu soundtrack

Run `node scripts/stage-akyu.mjs "<TH04 web/bgm/akyu directory>" --desktop` with the Vol. 1 manifest and 22 numbered Opus files. This verifies and stages the recordings under `artifacts/runtime/akyu`. The optional `--desktop` flag uses FFmpeg to prepare `build/GENSO/akyu` for Windows. Keep that folder alongside the game archives.

FM26 and FM86 work without additional recordings. The repository does not include the Akyu tracks.

## Controls

| Key | Action |
|---|---|
| Arrow keys / Numpad | Move or navigate menus |
| `Z` / `J` / `Enter` / `Space` | Shoot or confirm |
| `X` / `K` | Bomb or backspace during high score entry |
| `Shift` | Move slowly |
| `Esc` | Pause or go back |
| Title menu: `Practice` / `Replay` | Choose with the arrows and confirm with `Z` or `Enter`. `P` opens Practice and `R` opens Replay. |
| `Tab` in Option | Switch between Main, Display and Sound |
| `F11` | Toggle fullscreen on Windows |
| `I` during play | Toggle detailed stats and input display |
| `Backspace` / `F12` | Toggle the upper-left assist panel / open advanced settings |
| `F2` / `F4` / `F6` / `F7` with save states enabled on Windows | Save, load, previous slot, next slot |
| `F1` to `F7` (hold `Ctrl` when save states are on), then `U` during play | Toggle invincibility, infinite lives, Dream lock, bomb lock, power lock, timer lock, auto-bomb and enemy invincibility, respectively |
| `F4` / `F5` in the Music Room | Preview or stop / switch source. Left and right also switch sources |

## Build

Run the following commands from the repository root.

### Windows build

You'll need CMake 3.20 or later, Ninja, MinGW-w64 with C++17 support, Node.js and the SDL3 MinGW SDK. Replace the example path with your SDL3 installation directory.

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DTH04_SDL3_ROOT="C:/path/to/SDL3/x86_64-w64-mingw32"
cmake --build build --target th04-port -j
```

Run `build/th04-port.exe`. If you use `run_th04_port.bat`, put the game files in `build/GENSO/`.

To make a Windows package, run `python scripts/package-windows.py` with Python 3.10 or later in a clean Git checkout. If you use an external SDL3 SDK, set the `TH04_SDL3_ROOT` environment variable first. The script writes the ZIP and its SHA-256 checksum to `dist/`.

### Browser build

You'll need Node.js, Python 3 and an activated Emscripten SDK.

```powershell
node scripts/build-eagler.mjs
python scripts/serve-web.py
```

Open [the local page](http://127.0.0.1:8044/).

For a direct launch after building, put the two game files in `build/GENSO/` and run `python scripts/play-local.py` (or `run_web_local.bat` on Windows). This uses port 8045 and has separate browser saves from port 8044.

## Tests and comparisons

Each push or pull request to `main` or `classic` builds Windows and Web packages and tests the [comparison tools](tools/README.md#english) on synthetic data. Open a workflow run and choose the Windows, Web or tools ZIP under **Artifacts**. These are test builds. Full comparisons against the original require local game files.

On Windows, install NumPy and Pillow with `python -m pip install -r tools/requirements.txt`, then run `python -B -m unittest discover -s tools`. The [runtime regression checks](tools/README_trace.md#runtime-regression-checks) also need the original files and a reference recording.

- [Frame comparisons and results](tools/audit/README.md)
- [Recording the original](tools/README_recorder.md) and [side-by-side comparison](tools/README_side_by_side.md)
- [Code review notes](docs/rec98-audit-status.md) and [second review](docs/rec98-audit-round2.md)

## Credits and licensing

Touhou Project and the original *Lotus Land Story* belong to ZUN. The application icon uses the cover art of *Lotus Land Story*. This project is unaffiliated with the original author.

Thanks to the authors and contributors of ReC98 and eagler-touhou. The practice interface draws on [thprac](https://github.com/touhouworldcup/thprac). The port uses [ymfm](https://github.com/aaronsgiles/ymfm) for sound synthesis, [Dear ImGui](https://github.com/ocornut/imgui) for the practice menu and [SDL3](https://github.com/libsdl-org/SDL) on Windows.

See [LICENSE](LICENSE) for the project license, [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt) for third-party credits and terms, and the [license for the shared eagler-touhou headers](third_party/eagler-common/LICENSE).
