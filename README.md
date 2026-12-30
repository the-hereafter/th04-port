# th04-port

English | [简体中文](README_zh.md)

A port of *東方幻想郷 〜 Lotus Land Story* (TH04) for Windows and web browsers.

[PC-98 comparison tools and adaptation guide](tools/README.md#english) · [Automated builds](https://github.com/the-hereafter/th04-port/actions/workflows/build.yml?query=branch%3Aclassic)

This branch (`classic`) uses the TH04 disassembly and reconstructed source code from [ReC98](https://github.com/nmlgc/ReC98) as references to reproduce the gameplay and visuals of the PC-98 original as closely as possible. The port has been refactored twice and serves as a reference for further development.

**Classic** · [Windows x64 (ZIP)](https://github.com/the-hereafter/th04-port/releases/download/win64-4f0ba89/th04-port-win64-4f0ba89.zip) · [Web (ZIP)](https://github.com/the-hereafter/th04-port/releases/download/win64-4f0ba89/th04-port-web-4f0ba89.zip) · [Release notes and checksums](https://github.com/the-hereafter/th04-port/releases/tag/win64-4f0ba89)

## Run

Neither the repository nor the Windows package includes the original game data. You'll need these two files from your copy of TH04. Keep the original filenames.

- `東方幻想.郷`
- `幻想郷ED.DAT`

You can also include `MIKO.CFG` and `GENSOU.SCR` to import the original settings and high scores.

Both platforms also accept a ZIP of the game directory, a PC-98 HDI disk image or a ZIP containing a single HDI. Keep both required files in the same directory. ZIP entries must be stored or Deflate-compressed and unencrypted. HDI images must use FAT12 or FAT16. The ZIP and the HDI each have a 256 MiB limit. The game reads the original files without modifying them and keeps saves separately.

### Windows

Extract the Classic Windows x64 ZIP to a writable directory. Put the game files in the included `GENSO` folder and run `th04-port.exe`. Leave both DLLs next to the executable.

Place one game ZIP or HDI in `GENSO`, or drop it onto `th04-port.exe`. Automatic discovery prefers loose game files. Use `--assets` to select a directory, ZIP or HDI explicitly.

```powershell
.\th04-port.exe --assets "C:\path\to\GENSO"
.\th04-port.exe --assets "C:\path\to\TH04.zip"
.\th04-port.exe --assets "C:\path\to\game.hdi"
```

Normal play opens only the game window. For diagnostic output, run `.\th04-port.exe --console` in PowerShell from the program directory, or append a space and `--console` to the target of a Windows shortcut. Exit from the game so progress can be saved. Comparison tools keep their existing pipes and redirected output.

### Browser

Select or drop the loose files, a ZIP or an HDI onto the game page, then start the game. Your browser stores the files and your progress locally. Return using the same browser profile and address, including the port number. Clearing site data also removes your saves. See the [browser guide](docs/web.md) for details.

### Controls

Older `.rpy` files play using the current game rules and may desync. If that happens, use the version that recorded them.

| Key | Action |
|---|---|
| Arrow keys / Numpad | Move or navigate menus |
| `Z` / `J` / `Enter` / `Space` | Shoot or confirm |
| `X` / `K` | Bomb or backspace during high score entry |
| `Shift` | Move slowly |
| `Esc` | Pause or go back |
| `P` / `R` on the title screen | Practice / Replays |
| `F11` | Toggle fullscreen on Windows |
| `F12` / `Tab` | Advanced practice settings / Practice information |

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

## Tests and comparisons

Each push or pull request to `main` or `classic` builds Windows and Web packages and tests the [comparison tools](tools/README.md#english) on synthetic data. Open a workflow run and choose the Windows, Web or tools ZIP under **Artifacts**. These are test builds. Full comparisons against the original require local game files.

On Windows, install NumPy and Pillow with `python -m pip install -r tools/requirements.txt`, then run `python -B -m unittest discover -s tools`. The [runtime regression checks](tools/README_trace.md#runtime-regression-checks) also need the original files and a reference recording.

- [Frame comparisons and results](tools/audit/README.md)
- Refactoring and regression tests, [round 1](tools/audit/fix-results-r14.md) and [round 2](tools/audit/fix-results-r15.md)
- [Recording the original](tools/README_recorder.md) and [side-by-side comparison](tools/README_side_by_side.md)
- [Code review notes](docs/rec98-audit-status.md) and [second review](docs/rec98-audit-round2.md)

## Credits and licensing

Touhou Project and the original *Lotus Land Story* belong to ZUN. The application icon uses the cover art of *Lotus Land Story*. This project is unaffiliated with the original author.

Thanks to the authors and contributors of ReC98 and eagler-touhou. The practice interface draws on [thprac](https://github.com/touhouworldcup/thprac). The port uses [ymfm](https://github.com/aaronsgiles/ymfm) for sound synthesis, [Dear ImGui](https://github.com/ocornut/imgui) for the practice menu and [SDL3](https://github.com/libsdl-org/SDL) on Windows.

See [LICENSE](LICENSE) for the project license, [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt) for third-party credits and terms, and the [license for the shared eagler-touhou headers](third_party/eagler-common/LICENSE).
