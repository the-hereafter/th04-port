# th04-port

A native C++17 desktop port of **Touhou 04: Lotus Land Story (東方幻想郷 〜 Lotus Land Story)**, calibrated directly against [ReC98](https://github.com/nmlgc/ReC98) (`GAME=4`) and built on SDL3, OpenGL, built-in YM2608 (OPNA) PMD/EFC audio synthesis, and on-demand dynamic font rasterization.

## Highlights

- **4/4 Official 1998 PC-98 Attract Demos Verified**: `DEMO1.REC`, `DEMO2.REC`, `DEMO3.REC`, and `DEMO4.REC` all run through all **3,996 / 3,996 frames** (**15,984 consecutive frames** across Stages 1–4, Reimu A/B and Marisa A/B) with `miss=0` — reproducing original scroll bootstrap timing, 16-frame `bullet_zap`, midboss/enemy trajectories, score extends (3M/8M/15M/22M/30M), bombs, and RNG streams.
- **Complete Arcade & Ending Flow**: All 7 stages (Stages 1–6 + Extra), 8 bosses, 5 midbosses, Reimu A/B and Marisa A/B shot/bomb systems, Good/Bad endings, Staffroll, native TH04 `UDE.PI` Verdict scoring formula, `CONG00..14.PI` clear cards, and Music Room.
- **Self-Contained Desktop Media Stack**:
  - SDL3 + OpenGL framebuffer presentation with integer/aspect-preserving scaling and fullscreen toggle (`F11`).
  - Built-in YM2608 (OPNA) synthesizer for original PMD BGM tracks and `MIKO.EFC` sound effects.
  - Dynamic on-demand Win32 GDI text rasterization (CP932 / CP936 / UTF-8 / UTF-32) with no prebaked glyph atlases.
- **Built-in Practice & Replay Tools**: Integrated `thprac`-style Practice Mode with section warps across all stages, runtime HUD/hitbox/FPS controls, and native TH04 Replay (`TST4`) playback/recording.
- **Native Asset & Save Compatibility**: Loads original TH04 archives (`東方幻想.郷` and `幻想郷ED.DAT`) and imports settings/high scores from `MIKO.CFG` and `GENSOU.SCR` when present.

## Prerequisites

- **Original retail TH04 assets** (not included in this repository):
  - `東方幻想.郷`
  - `幻想郷ED.DAT`
  - Optional: `MIKO.CFG`, `GENSOU.SCR`
- **Build toolchain (Windows)**:
  - CMake 3.20+ and Ninja
  - MinGW-w64 (GCC / C++17)
  - Node.js (runs `scripts/prepare-source.mjs` at configure time)
  - SDL3 development SDK (`SDL3Config.cmake`)

## Build

Point `TH04_SDL3_ROOT` to your SDL3 prefix (or have SDL3 discoverable on `CMAKE_PREFIX_PATH`):

```powershell
cmake -S . -B build -G Ninja -DTH04_SDL3_ROOT="C:/path/to/SDL3/x86_64-w64-mingw32"
cmake --build build -j
```

Output executable: `build/th04-port.exe` (with `SDL3.dll` and `libwinpthread-1.dll` copied automatically on MinGW builds).

## Run

Launch by pointing `--assets` to your directory containing `東方幻想.郷` and `幻想郷ED.DAT`:

```powershell
.\build\th04-port.exe --assets "C:\path\to\GENSO"
```

Alternatively, place the retail data files in `build/` and launch via `run_th04_port.bat`.

### Headless Demo Verification

To run the full 4-demo attract cycle (`DEMO1..4.REC`, 15,984 gameplay frames) and inspect frame traces:

```powershell
.\build\th04-port.exe --assets "C:\path\to\GENSO" --trace --smoke-frames 20500
```

## Controls

| Key | Action |
|---|---|
| Arrow keys | Move / Menu navigation |
| `Z` / `Enter` | Shot / Confirm |
| `X` | Bomb / Cancel |
| `Shift` | Slow movement (focus) |
| `Esc` | Pause |
| `F11` | Toggle fullscreen |
| `F12` | Advanced Practice options |
| `Tab` | Toggle in-game Practice info |

## License & References

- Licensed under **GNU General Public License v3.0** — see [LICENSE](LICENSE).
- PC-98 behavioral reference: [nmlgc/ReC98](https://github.com/nmlgc/ReC98).
- Practice UI layout reference: [touhouworldcup/thprac](https://github.com/touhouworldcup/thprac) / [RUEEE/thprac](https://github.com/RUEEE/thprac).
