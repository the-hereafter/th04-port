# th04-port

English | [简体中文](README_zh.md)

A native C++17 desktop port of *Touhou 04: Lotus Land Story* (東方幻想郷) for Windows, powered by SDL3, OpenGL, and an integrated YM2608 (OPNA) PMD/EFC audio synthesizer.

This repository contains engine source code only and **does not include any copyrighted game data**. You must provide your own original TH04 archives to run it.

## Features

- **Full Arcade & Menu Flow**: Stages 1–6 + Extra, all bosses and midbosses, pre/post-boss dialogue, good/bad endings, staffroll, verdict screen, `OP` menus, music room, and `MIKO.CFG` / `GENSOU.SCR` import.
- **Verified Against PC-98 Hardware**: Calibrated against [ReC98](https://github.com/nmlgc/ReC98) (`GAME=4`) and live PC-98 DOSBox-X memory traces:
  - All four original attract demos (`DEMO1.REC`–`DEMO4.REC`, 15,984 frames total) complete with `miss=0` and exact terminal parity.
  - Includes live DOSBox-X recording and frame-by-frame trace verification tools (`tools/diff_trace.py`).
- **Practice Mode & Replays**: Press `P` on the title screen for Practice Mode (stage/section warps, HUD/hitbox overlays) and `R` for native `TST4` replay recording and playback.
- **Dynamic Text Rendering**: On-demand Win32 GDI font rasterization (CP932 / CP936 / UTF-8) with no prebaked glyph bitmaps.

## Required Game Files

Place the following files from your original PC-98 copy of *Touhou 04* into a `GENSO/` folder next to the executable (or pass `--assets <dir>`):

- `東方幻想.郷`
- `幻想郷ED.DAT`
- `MIKO.CFG`, `GENSOU.SCR` *(optional)*

## Prebuilt Releases

Prebuilt Windows x64 archives (`th04-port-win64.zip`, engine binaries only — no game assets included) are available on the [Releases](../../releases) page. Extract the archive, place the required game files in `GENSO/`, and run `run_th04_port.bat` or `th04-port.exe`.

## Building from Source (Windows / MinGW-w64)

Requirements: CMake 3.20+, Ninja, MinGW-w64 (C++17), Node.js, and the [SDL3](https://libsdl.org/) MinGW SDK.

```powershell
cmake -S . -B build -G Ninja -DTH04_SDL3_ROOT="C:/path/to/SDL3/x86_64-w64-mingw32"
cmake --build build -j
```

Run:

```powershell
.\build\th04-port.exe --assets "C:\path\to\GENSO"
```

## Controls

| Key | Action |
|---|---|
| Arrow keys | Move / Menu |
| `Z` / `Enter` / `Space` | Shot / Confirm |
| `X` | Bomb / Cancel |
| `Shift` | Focus (slow movement) |
| `Esc` | Pause |
| `P` / `R` (Title) | Practice Mode / Replay |
| `F11` | Toggle fullscreen |
| `F12` / `Tab` | Practice advanced options / HUD |

## Verification Tools

`tools/` contains the DOSBox-X live memory recorder (`record_dosbox_th04.py`), differential trace comparator (`diff_trace.py`), and asset-free recorder kit packager (`build_recorder_kit.py`). See `tools/README_trace.md` and `tools/README_recorder.md`.

## Legal & Acknowledgments

*Touhou Project* and *Lotus Land Story* are copyright Team Shanghai Alice (ZUN). This is an unofficial fan port and is not affiliated with or endorsed by Team Shanghai Alice.

- [ReC98](https://github.com/nmlgc/ReC98) — PC-98 disassembly and behavioral reference
- [thprac](https://github.com/touhouworldcup/thprac) (Ack / RUEEE / Touhou World Cup) — Practice menu layout, key monitor, and advanced option code
- [ymfm](https://github.com/aaronsgiles/ymfm) (Aaron Giles) — YM2608 (OPNA) FM/SSG emulation core
- [Dear ImGui](https://github.com/ocornut/imgui) — Practice overlay UI
- [SDL3](https://github.com/libsdl-org/SDL) — Windowing, input, and audio

See `LICENSE` and `THIRD_PARTY_NOTICES.txt` for full license texts.
