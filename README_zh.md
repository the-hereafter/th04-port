# th04-port

[English](README.md) | 简体中文

《東方幻想郷 〜 Lotus Land Story》（TH04）的 Windows 和浏览器移植版。

**Main** · [Windows x64 (ZIP)](https://github.com/the-hereafter/th04-port/releases/download/win64-6e9918f/th04-port-win64-6e9918f.zip) · [Web (ZIP)](https://github.com/the-hereafter/th04-port/releases/download/win64-6e9918f/th04-port-web-6e9918f.zip) · [版本说明和校验值](https://github.com/the-hereafter/th04-port/releases/tag/win64-6e9918f)

[PC-98 自动对照工具与其他旧作适配说明](tools/README.md) · [自动构建下载](https://github.com/the-hereafter/th04-port/actions/workflows/build.yml?query=branch%3Amain)

从标题菜单的 **Practice** 可以直接练习指定难度和 Boss 阶段，**Replay** 可以从录像中的指定关卡开始播放。游戏提供日语、英语、简体中文和繁体中文。进入 **Option** 后，在第一页的 **Language** 切换语言。

本文介绍主线 `main`。

[Classic 分支](https://github.com/the-hereafter/th04-port/tree/classic)参照 [ReC98](https://github.com/nmlgc/ReC98) 中 TH04 的反汇编和重建源码，尽量还原 PC-98 原版的游戏逻辑和画面。Classic 的移植代码经过两轮重构，可供后续开发参考。Classic 不含下文介绍的多语言选项和 Windows 快照存档功能。

**Classic** · [Windows x64 (ZIP)](https://github.com/the-hereafter/th04-port/releases/download/win64-4f0ba89/th04-port-win64-4f0ba89.zip) · [Web (ZIP)](https://github.com/the-hereafter/th04-port/releases/download/win64-4f0ba89/th04-port-web-4f0ba89.zip) · [版本说明和校验值](https://github.com/the-hereafter/th04-port/releases/tag/win64-4f0ba89)

## 运行

仓库和压缩包都不含原版游戏资源。请自行准备以下两个文件，保留原文件名。

- `東方幻想.郷`
- `幻想郷ED.DAT`

需要查找原版资源时，可以在莉莉云或东方云搜索「东方幻想乡」或「TH04」。

如果想导入原版设置和高分榜，也可以一并放入 `MIKO.CFG` 和 `GENSOU.SCR`。

可以直接使用散文件，也可使用原版游戏目录的 ZIP、PC-98 的 HDI 镜像，或只含一份 HDI 的 ZIP。两份必需文件应在同一目录。支持未加密的存储或 Deflate ZIP，HDI 支持 FAT12 和 FAT16。ZIP 和 HDI 各自上限为 256 MiB。游戏只读取其中的资源，存档另存。

### Windows

如果使用 [Releases](https://github.com/the-hereafter/th04-port/releases) 中的 Windows x64 压缩包，请完整解压到可写目录，把原版文件放进包内的 `GENSO` 文件夹，然后运行 `th04-port.exe`。两个 DLL 请留在程序旁边。

使用 ZIP 或 HDI 时，把一份文件放进 `GENSO`，或直接拖到 `th04-port.exe` 上。自动查找时优先使用散文件。也可用 `--assets` 指定目录、ZIP 或 HDI。

```powershell
.\th04-port.exe --assets "C:\path\to\GENSO"
.\th04-port.exe --assets "C:\path\to\TH04.zip"
.\th04-port.exe --assets "C:\path\to\game.hdi"
```

正常启动时只显示游戏窗口。如需查看日志，在程序目录打开 PowerShell，运行 `.\th04-port.exe --console`。也可以在 Windows 快捷方式的“目标”末尾加上空格和 `--console`。请从游戏内正常退出，以便保存进度。对照工具使用的管道和重定向文件会保留。

### 浏览器

打开游戏页面，选择或拖入散文件、一份 ZIP 或一份 HDI，点击启动。浏览器会在本地保存资源和进度。再次游玩时请使用同一浏览器和网址，包括端口。清除站点数据也会清除存档。详见[浏览器版说明](docs/web.md)。

Windows 版可将环境变量 `TH04_PC98_FONT` 设为 2048×2048 的 PC-98 字库 BMP 文件路径，用于显示日文原文。

## 练习与录像

About 页面藏有与三面道中曲有关的键盘秘籍，可以解锁 Extra 和全部练习关卡，不会改写通关记录。

### 练习指定阶段

1. 在标题菜单选择 **Practice**。选关时按上下键选关、左右键切换难度。Extra 的难度固定，切回普通关卡会恢复之前的难度。
2. 选择起点，可以从关卡开头开始，也可以直接练习道中 Boss 或关底 Boss 的指定阶段。五面和六面没有道中 Boss，对应的起点分别是波纹阵和铁皮妖精首次出场。按需调整残机、Bomb、Power 和梦点等初始值。梦点滑条范围为 0 到 7，默认是 0。
3. 在 **F12 → UI 样式** 设置血条、原版血条 Boss 信息和计时单位。用上下键选中页标题，再按左右键翻页。实战中按 `I` 查看按键、剩余时间和血量详情。四面魔理沙的魔球、六面幽香的十字各有独立血量。平时看血条上的分界和倒计时即可。

练习中的 **MISS 按中弹计数**。例如，中弹后成功发动决死 Bomb，残机不会减少，但仍记一次中弹。决死成功不会触发自动重试。二面胡桃对话前是否发弹及发弹时机遵循原版难度规则。

### 快照存档（仅 Windows）

在标题菜单进入 **Option → 常规 → 快照存档**，用左右键切换。默认关闭。开启后使用下表的快捷键，thprac 的 `F1` 至 `F7` 改为 `Ctrl + F1` 至 `Ctrl + F7`。关闭后恢复原来的单键操作，已有快照会保留。网页版始终使用原来的 thprac 键位。

正篇、Extra 和练习中可以保存当前进度。比如在进入一段弹幕前存档，打完后读档，就能换一种走位比较得分。暂停时也可以存档。

| 按键 | 操作 |
|---|---|
| `F2` | 将当前进度写入所选槽位，直接覆盖旧快照 |
| `F4` | 在标题画面或关卡内读档，立即接手操作 |
| `F6` / `F7` | 切换到上一个或下一个槽位，查看关卡、帧号和得分 |

共 10 个槽位（0 至 9），启动时选中 0。Windows 将 `th04_slot0.state` 至 `th04_slot9.state` 放在与配置相同的目录。

读档不要求达到任何分数。读档会恢复存档时的得分和即时辅助状态。**读档后的正篇和 Extra 仍可登记高分**。结算时分数须大于 0 且不低于对应角色、难度的第 10 名。正篇须开启 Turbo，Extra 不受此限。练习模式和使用过即时辅助的成绩不计入高分榜。

只存档不影响本局记录。读档后不记录通关、不解锁新关卡，也不能保存正式录像。关闭辅助并重新开局即可正常记录。

快照通过本关的初始状态和操作记录恢复进度。关卡越长，读档可能越慢。背景音乐从当前曲目开头播放。建议使用同一版本读档，更新游戏逻辑后旧快照可能无法恢复。开场标志、续关菜单、自动演示和录像播放期间无法存档。

### 保存和播放

旧版 `.rpy` 仍可尝试播放。回放采用当前版本的游戏规则，可能出现失步。遇到这种情况，请用录制时的版本播放。

正篇中按 `Esc` 可以继续、重新开始、保存录像后退出或直接退出。想看某一面时，在标题菜单选 **Replay** 或按 `R`，左右键切换列表，上下键选录像，按 `Z` 或 `Enter` 确认，再选择要播放的关卡。

**确认续关或启用过即时辅助后，本局不能再保存或导出录像。** 中途关掉辅助也不会恢复保存资格；请关掉辅助后重新开局。只查看游戏详情或打开辅助面板不会禁用录像。正篇录像与实玩一样，每面开始时梦点归零；练习录像保留设定值。

**Option → 常规 → 单帧输入** 默认开启。游玩时，在两次逻辑采样之间按下又松开的按键会生效一帧，适用于方向键、小键盘斜向键、Shift、Z／空格和 X。同一帧内连点同一个键只算一次。回放使用录像中记录的输入，不受此开关影响。

## 显示与声音

在 **Option** 按 `Tab` 切换页面。菜单、对话、结局和音乐室等使用所选语言，右侧计分面板保留原版日文。字体在运行时加载，详见[多语言说明](docs/localization.md)。

| 画面选项 | 新存档默认值 | 效果 |
|---|---|---|
| 判定点 | 关闭 | 可选关闭、红色或绿色。按住 `Shift` 显示，F12 可设置常驻 |
| 碰撞箱 | 关闭 | 可改为只显示自机或显示全部 |
| 平滑 | 关闭 | 在逻辑帧之间补间自机、弹幕和背景滚动，保留精灵贴图的像素边缘 |
| 闪烁 | 正常 | 选择减弱时，白闪和飞溅火花以 50% 不透明度显示，保留 Bomb 立绘、命中爆炸和自机无敌闪烁 |
| 关卡开场 | 开启 | 关闭后跳过关卡标题过场，直接开始关卡音乐 |
| 画面比例 | 16:10 | Windows 和网页版均显示完整的 640×400 游戏区域，去掉上下各 40 行留白。可选 4:3、16:9 或拉伸铺满窗口 |

声音页可分别调整音乐和音效音量。切换到 FM 或 Beep 时会试听一次，关闭音效时保留音量设置。音乐室底部的 `F4` 和 `F5` 也可以直接点击。音乐室与声音设置共用音源选择。

### 可选音源：幺乐团的历史 1

使用含有清单及 22 首 Opus 录音的目录运行 `node scripts/stage-akyu.mjs "<TH04 web/bgm/akyu 目录>" --desktop`。脚本校验曲目并放到 `artifacts/runtime/akyu`。可选的 `--desktop` 参数会用 FFmpeg 转换桌面音源，生成的 `build/GENSO/akyu` 目录与两个游戏数据文件放在一起。

无需额外录音即可使用 FM26 和 FM86。仓库不含幺乐团录音。

## 常用按键

| 按键 | 用途 |
|---|---|
| 方向键 / 数字小键盘 | 移动、选择 |
| `Z` / `J` / `Enter` / `Space` | 射击、确认 |
| `X` / `K` | 使用 Bomb、登记高分时退格 |
| `Shift` | 低速移动 |
| `Esc` | 暂停、返回 |
| 标题菜单 `Practice` / `Replay` | 方向键选择练习或回放，按 `Z` 或 `Enter` 确认。也可按 `P` 进入练习、`R` 进入回放。 |
| 设置菜单中按 `Tab` | 切换 Main、Display 和 Sound 页面 |
| `F11` | 切换全屏（Windows） |
| 游戏中的 `I` | 切换详情与按键显示 |
| `Backspace` / `F12` | 切换左上角辅助面板 / 打开高级设置 |
| 游戏中的 `F1` 至 `F7`（开启快照时加按 `Ctrl`）、`U` | 依次切换无敌、锁残、锁梦点、锁 Bomb、锁 Power、锁时、自动 Bomb、敌人无敌 |
| Windows 开启快照后，`F2` / `F4` / `F6` / `F7` | 存档、读档、上一个槽位、下一个槽位 |
| 音乐室中的 `F4` / `F5` | 试听或停止 / 切换音源，也可用左右键切换音源 |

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

如需跳过文件选择页，构建后把两个原版文件放入 `build/GENSO/`，运行 `python scripts/play-local.py` 或在 Windows 上双击 `run_web_local.bat`。直启页使用 8045 端口，与 8044 页面的浏览器存档相互独立。

## 测试与对照

向 `main` 或 `classic` 推送代码、提交 PR 时会自动构建 Windows 和 Web 版，并用合成数据测试[对照工具](tools/README.md)。在对应运行页面的 **Artifacts** 下可分别下载 Windows、Web 和工具源码包。自动构建供测试使用。与原版逐帧对照仍需自备游戏文件。

在 Windows 上用 `python -m pip install -r tools/requirements.txt` 安装 NumPy 和 Pillow，再运行 `python -B -m unittest discover -s tools`。运行游戏的[回归测试](tools/README_trace.md#runtime-regression-checks)还需要原版文件和参考录像。

- [逐帧对照方法与历次结果](tools/audit/README.md)
- [原版录制](tools/README_recorder.md)和[双窗对照](tools/README_side_by_side.md)
- [代码核对记录](docs/rec98-audit-status.md)和[第二轮复查](docs/rec98-audit-round2.md)

## 致谢与许可

《东方Project》和《东方幻想乡》原作版权归 ZUN 所有。应用图标取自《东方幻想乡》封面。本项目与原作者无关联。

感谢 ReC98 和 eagler-touhou 的作者与贡献者。练习界面参考了 [thprac](https://github.com/touhouworldcup/thprac)，音频合成使用 [ymfm](https://github.com/aaronsgiles/ymfm)，练习菜单使用 [Dear ImGui](https://github.com/ocornut/imgui)，Windows 版使用 [SDL3](https://github.com/libsdl-org/SDL)。

项目许可见 [LICENSE](LICENSE)。第三方代码的来源和许可见 [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt) 和 [eagler-touhou 公共头文件许可](third_party/eagler-common/LICENSE)。
