# th04-port

English | [简体中文](README_zh.md)

A native C++17 desktop port of **Touhou 04: Lotus Land Story (東方幻想郷 〜 Lotus Land Story)**, audited function-by-function to **100% coverage** against [ReC98](https://github.com/nmlgc/ReC98) (`GAME=4`, commit `b6ba5b0`) and built on SDL3, OpenGL, built-in YM2608 (OPNA) PMD/EFC audio synthesis, and on-demand dynamic font rasterization.

This repository contains engine source code only and **redistributes no original retail game assets**.

## Highlights

- **100% ReC98 Function-by-Function Parity Closure**: Every procedure across `th04_main.asm` (323/323), `th04_maine.asm` (25/25), and the `th04/` C++/ASM modules has been audited and aligned against ReC98 — covering shared enemy bullet templates, PC-98 4-bit hardware palette tones, bitplane masks, Stage 4 dirty-halftile lighting, playfield shake, dual-VSync boss explosion cadence, RNG streams, and difficulty-indexed `EYE0..4.CDG` eyecatches. See [docs/rec98-audit-status.md](docs/rec98-audit-status.md) and [docs/th04-rec98-audit.html](docs/th04-rec98-audit.html).
- **4/4 Official 1998 PC-98 Attract Demos Verified**: `DEMO1.REC`–`DEMO4.REC` all run through all **3,996 / 3,996 frames** (**15,984 consecutive frames** across Stages 1–4, Reimu A/B and Marisa A/B) with `miss=0` and bit-identical non-demo `TST4` physics/RNG parity, plus DOSBox-X lossless ZMBV AVI visual comparison.
- **Complete Arcade & Ending Flow**: All 7 stages (Stages 1–6 + Extra), 8 bosses, 5 midbosses, Reimu A/B and Marisa A/B shot/bomb systems, Good/Bad endings, Staffroll, native TH04 `UDE.PI` Verdict scoring formula, `CONG00..14.PI` clear cards, and Music Room.
- **Self-Contained Desktop Media Stack**:
  - SDL3 + OpenGL framebuffer presentation with aspect-preserving scaling, letterbox-mapped mouse UI, multi-alias key state tracking, and fullscreen toggle (`F11`).
  - Built-in YM2608 (OPNA) synthesizer for original PMD BGM tracks, native `KAJA_SONG_FADE` fadeouts, and `MIKO.EFC` sound effects.
  - Dynamic on-demand Win32 GDI text rasterization (CP932 / CP936 / UTF-8 / UTF-32) with no prebaked glyph atlases.
- **Built-in Practice & Deterministic Replay Tools**: Integrated `thprac`-style Practice Mode with section warps across all stages, runtime HUD/hitbox/FPS controls, atomic saves, and native TH04 Replay (`TST4` + cross-stage `TCR4` carryover) recording/playback.
- **Verification Tooling**: `tools/` includes DOSBox-X memory recording (`record_dosbox_th04.py`), trace comparison (`diff_trace.py`), live side-by-side emulator/port viewer (`side_by_side_th04.py`), and frame-by-frame visual diffing (`diff_visual.py`).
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

Alternatively, place the retail data files in `GENSO/` alongside the executable and launch via `run_th04_port.bat`.

### Headless Demo Verification

To run the full 4-demo attract cycle (`DEMO1..4.REC`, 15,984 gameplay frames) and inspect frame traces:

```powershell
.\build\th04-port.exe --assets "C:\path\to\GENSO" --trace --smoke-frames 20500
```

## Controls

| Key | Action |
|---|---|
| Arrow keys / Numpad | Move / Menu navigation |
| `Z` / `J` / `Enter` / `Space` | Shot / Confirm |
| `X` / `K` | Bomb (and backspace in High Score entry) |
| `Shift` | Slow movement (focus) |
| `Esc` | Pause / Menu cancel |
| `P` / `R` (Title) | Practice Mode / Replay |
| `F11` | Toggle fullscreen |
| `F12` | Advanced Practice options |
| `Tab` | Toggle in-game Practice info |

## License & References

- Licensed under **GNU General Public License v3.0** — see [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt).
- PC-98 behavioral reference: [nmlgc/ReC98](https://github.com/nmlgc/ReC98).
- Practice UI layout reference: [touhouworldcup/thprac](https://github.com/touhouworldcup/thprac) / [RUEEE/thprac](https://github.com/RUEEE/thprac).
