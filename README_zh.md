# th04-port

[English](README.md) | 简体中文

《東方幻想郷 〜 Lotus Land Story》（TH04）的 Windows 和浏览器移植版。

[PC-98 自动对照工具与其他旧作适配说明](tools/README.md) · [自动构建下载](https://github.com/the-hereafter/th04-port/actions/workflows/build.yml?query=branch%3Aclassic)

本分支（`classic`）参照 [ReC98](https://github.com/nmlgc/ReC98) 中 TH04 的反汇编和重建源码，尽量还原 PC-98 原版的游戏逻辑和画面。移植代码经过两轮重构，可供后续开发参考。

**Classic** · [Windows x64 (ZIP)](https://github.com/the-hereafter/th04-port/releases/download/win64-4f0ba89/th04-port-win64-4f0ba89.zip) · [Web (ZIP)](https://github.com/the-hereafter/th04-port/releases/download/win64-4f0ba89/th04-port-web-4f0ba89.zip) · [版本说明和校验值](https://github.com/the-hereafter/th04-port/releases/tag/win64-4f0ba89)

## 运行

仓库和压缩包都不含原版游戏资源。请自行准备以下两个文件，保留原文件名。

- `東方幻想.郷`
- `幻想郷ED.DAT`

如果想导入原版设置和高分榜，也可以一并放入 `MIKO.CFG` 和 `GENSOU.SCR`。

可以直接使用散文件，也可使用原版游戏目录的 ZIP、PC-98 的 HDI 镜像，或只含一份 HDI 的 ZIP。两份必需文件应在同一目录。支持未加密的存储或 Deflate ZIP，HDI 支持 FAT12 和 FAT16。ZIP 和 HDI 各自上限为 256 MiB。游戏只读取其中的资源，存档另存。

### Windows

请将 Classic Windows x64 压缩包完整解压到可写目录，把原版文件放进包内的 `GENSO` 文件夹，然后运行 `th04-port.exe`。两个 DLL 请留在程序旁边。

使用 ZIP 或 HDI 时，把一份文件放进 `GENSO`，或直接拖到 `th04-port.exe` 上。自动查找时优先使用散文件。也可用 `--assets` 指定目录、ZIP 或 HDI。

```powershell
.\th04-port.exe --assets "C:\path\to\GENSO"
.\th04-port.exe --assets "C:\path\to\TH04.zip"
.\th04-port.exe --assets "C:\path\to\game.hdi"
```

正常启动时只显示游戏窗口。如需查看日志，在程序目录打开 PowerShell，运行 `.\th04-port.exe --console`。也可以在 Windows 快捷方式的“目标”末尾加上空格和 `--console`。请从游戏内正常退出，以便保存进度。对照工具使用的管道和重定向文件会保留。

### 浏览器

打开游戏页面，选择或拖入散文件、一份 ZIP 或一份 HDI，点击启动。浏览器会在本地保存资源和进度。再次游玩时请使用同一浏览器和网址，包括端口。清除站点数据也会清除存档。详见[浏览器版说明](docs/web.md)。

### 常用按键

旧版 `.rpy` 仍可尝试播放。回放采用当前版本的游戏规则，可能出现失步。遇到这种情况，请用录制时的版本播放。

| 按键 | 用途 |
|---|---|
| 方向键 / 数字小键盘 | 移动、选择 |
| `Z` / `J` / `Enter` / `Space` | 射击、确认 |
| `X` / `K` | 使用灵击、登记高分时退格 |
| `Shift` | 低速移动 |
| `Esc` | 暂停、返回 |
| 标题界面的 `P` / `R` | 练习、录像回放 |
| `F11` | 切换全屏（Windows） |
| `F12` / `Tab` | 练习高级设置、信息面板 |

## 从源码构建

在仓库根目录运行以下命令。

### Windows 版

需要 CMake 3.20 以上、Ninja、支持 C++17 的 MinGW-w64、Node.js 和 SDL3 MinGW SDK。将示例路径替换为本机 SDL3 的安装目录。

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DTH04_SDL3_ROOT="C:/path/to/SDL3/x86_64-w64-mingw32"
cmake --build build --target th04-port -j
```

编译后运行 `build/th04-port.exe`。如果使用 `run_th04_port.bat`，把原版文件放在 `build/GENSO/`。

如需打包，在干净的 Git 工作区用 Python 3.10 以上版本运行 `python scripts/package-windows.py`。使用外部 SDL3 SDK 时，先设置环境变量 `TH04_SDL3_ROOT`。压缩包和 SHA-256 校验文件会写入 `dist/`。

### 浏览器版

需要 Node.js、Python 3 和已激活的 Emscripten SDK。

```powershell
node scripts/build-eagler.mjs
python scripts/serve-web.py
```

打开[本地页面](http://127.0.0.1:8044/)即可。

## 测试与对照

向 `main` 或 `classic` 推送代码、提交 PR 时会自动构建 Windows 和 Web 版，并用合成数据测试[对照工具](tools/README.md)。在对应运行页面的 **Artifacts** 下可分别下载 Windows、Web 和工具源码包。自动构建供测试使用。与原版逐帧对照仍需自备游戏文件。

在 Windows 上用 `python -m pip install -r tools/requirements.txt` 安装 NumPy 和 Pillow，再运行 `python -B -m unittest discover -s tools`。运行游戏的[回归测试](tools/README_trace.md#runtime-regression-checks)还需要原版文件和参考录像。

- [逐帧对照方法与历次结果](tools/audit/README.md)
- [第一轮重构记录](tools/audit/fix-results-r14.md)和[第二轮重构记录](tools/audit/fix-results-r15.md)
- [原版录制](tools/README_recorder.md)和[双窗对照](tools/README_side_by_side.md)
- [代码核对记录](docs/rec98-audit-status.md)和[第二轮复查](docs/rec98-audit-round2.md)

## 致谢与许可

《东方Project》和《东方幻想乡》原作版权归 ZUN 所有。应用图标取自《东方幻想乡》封面。本项目与原作者无关联。

感谢 ReC98 和 eagler-touhou 的作者与贡献者。练习界面参考了 [thprac](https://github.com/touhouworldcup/thprac)，音频合成使用 [ymfm](https://github.com/aaronsgiles/ymfm)，练习菜单使用 [Dear ImGui](https://github.com/ocornut/imgui)，Windows 版使用 [SDL3](https://github.com/libsdl-org/SDL)。

项目许可见 [LICENSE](LICENSE)。第三方代码的来源和许可见 [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt) 和 [eagler-touhou 公共头文件许可](third_party/eagler-common/LICENSE)。
