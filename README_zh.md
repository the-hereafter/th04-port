# th04-port

[English](README.md) | 简体中文

《東方幻想郷 〜 Lotus Land Story》（TH04）的现代 Windows 原生 C++17 移植版，基于 SDL3、OpenGL 与内置 YM2608（OPNA）PMD/EFC 音频合成器实现。

本仓库仅包含引擎源代码，**不包含任何原版游戏资源文件**。运行需要自行提供合法拥有的原版 TH04 数据文件。

## 主要特性

- **完整流程**：1–6 面 + Extra、全 Boss / 中 Boss、战前战后对话、好/坏结局、Staffroll、战绩评价界面、`OP` 主菜单、音乐室，以及 `MIKO.CFG` / `GENSOU.SCR` 存档与设置导入。
- **原版对齐校验**：对照 [ReC98](https://github.com/nmlgc/ReC98)（`GAME=4`）与 PC-98 DOSBox-X 实机内存录屏验证：
  - 全部 4 段官方片头演示（`DEMO1.REC`–`DEMO4.REC`，共 15,984 帧）零失误通关且终局状态完全一致；
  - 附带 DOSBox-X 实机录制与逐帧比对工具（`tools/diff_trace.py`）。
- **练习模式与录像**：标题界面按 `P` 进入练习模式（选关/选段/辅助信息），按 `R` 录制与回放原生 `TST4` 录像。
- **动态字体渲染**：通过 Win32 GDI 按需渲染文字（支持 CP932 / CP936 / UTF-8），不包含预生成字形位图。

## 所需原版文件

将原版 PC-98《东方幻想乡》的以下文件放入可执行文件同级的 `GENSO/` 目录（或通过 `--assets <目录>` 指定）：

- `東方幻想.郷`
- `幻想郷ED.DAT`
- `MIKO.CFG`、`GENSOU.SCR`（可选）

## 预编译版本

可在 [Releases](../../releases) 页面下载 Windows x64 预编译压缩包（`th04-port-win64.zip`，仅含引擎与运行库，不含原版游戏文件）。解压后将所需原版文件放入 `GENSO/` 目录，运行 `run_th04_port.bat` 或 `th04-port.exe` 即可。

## 从源码编译（Windows / MinGW-w64）

环境依赖：CMake 3.20+、Ninja、MinGW-w64（C++17）、Node.js，以及 [SDL3](https://libsdl.org/) MinGW SDK。

```powershell
cmake -S . -B build -G Ninja -DTH04_SDL3_ROOT="C:/path/to/SDL3/x86_64-w64-mingw32"
cmake --build build -j
```

运行：

```powershell
.\build\th04-port.exe --assets "C:\path\to\GENSO"
```

## 默认按键

| 按键 | 功能 |
|---|---|
| 方向键 | 移动 / 菜单选择 |
| `Z` / `Enter` / `Space` | 射击 / 确认 |
| `X` | 放雷 / 取消 |
| `Shift` | 低速移动 |
| `Esc` | 暂停 |
| `P` / `R`（标题界面） | 练习模式 / 录像回放 |
| `F11` | 切换全屏 |
| `F12` / `Tab` | 练习高级设置 / 信息面板 |

## 校验工具

`tools/` 目录提供 DOSBox-X 实机内存录制脚本（`record_dosbox_th04.py`）、逐帧比对器（`diff_trace.py`）和无商业资源的独立录制包打包脚本（`build_recorder_kit.py`），详见 `tools/README_trace.md` 与 `tools/README_recorder.md`。

## 版权声明与致谢

《东方Project》与《东方幻想乡》版权归上海爱丽丝幻乐团（ZUN）所有。本项目为非官方同人移植，与原作者无关联。

- [ReC98](https://github.com/nmlgc/ReC98) — PC-98 原版反汇编与行为参考
- [thprac](https://github.com/touhouworldcup/thprac)（Ack / RUEEE / Touhou World Cup）— 练习模式界面布局、按键监视器及高级选项代码
- [ymfm](https://github.com/aaronsgiles/ymfm)（Aaron Giles）— YM2608（OPNA）FM/SSG 合成核心
- [Dear ImGui](https://github.com/ocornut/imgui) — 练习模式界面
- [SDL3](https://github.com/libsdl-org/SDL) — 窗口、输入与音频后端

完整许可文本见 `LICENSE` 与 `THIRD_PARTY_NOTICES.txt`。
