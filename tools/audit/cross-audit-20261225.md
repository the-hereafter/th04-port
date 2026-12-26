# 2026-12-25 三方交叉审计 · Windows main

**结论**　四段 DEMO 和七关共 121,159 个逻辑帧，在本仓库已经纳入比较的字段、对象槽位和关卡专有状态上均未检出差异。另有两个计时值不能直接按当前日志判等。五面画面对照仍有 1,022 帧存在像素差异。以上结果只覆盖留存样本。

本轮承接[第六、七轮](cross-audit-flow.md)。审计范围为 Windows x64 的 `main`，从 `3a35451` 到 `d3c4296`。保留原报告的 A、R、L、F 编号，方便追溯。OpenTouhou 用来发现疑点，最终按 [ReC98 GAME=4 b6ba5b0](https://github.com/nmlgc/ReC98/tree/b6ba5b0a529edbb31efdf8c0e939263804f8ee47)、零售版程序及 DOSBox-X 采集判断。下文 MAIN、MAINE 指该版本的 `th04_main.asm`、`th04_maine.asm`。

整理时以 `cfcd0d1` 的 [compare.py](compare.py) 重读留存的两侧日志，复算五面逐帧统计，并核对提交。原报告未固定 OpenTouhou 版本，复核字段定义参照[本地留存的 9277c99](https://github.com/Cirno-Labs/opentouhou/blob/9277c99a0d0b73338b1c72b50a6710bef6f08076/replay/th04/fields.h)。未重新录制，不能据此给后续构建、平滑显示、Web 或 classic 签署验收结论。

## 逻辑对照覆盖了什么

原报告的“57 列”沿用了 OpenTouhou 的表名。两套工具的字段划分不同，复核按 [FIELDS 和 STAGE_FIELDS](compare.py#L33) 以及 [compare()](compare.py#L193) 实际检查的内容统计。

| 样本 | 游戏帧 | 每帧标量 | 对象及额外状态 | 检出差异帧 |
| --- | ---: | ---: | --- | ---: |
| DEMO 1–4，各 3,996 帧 | 15,984 | 53 | 7 类对象 | 0 |
| 一至六面及 Extra | 105,175 | 53 + 5 | 12 类对象及采集到的 `boss_private` 键 | 0 |

- 先核对段号、帧号、记录类型，再比较标量与对象槽位的存在性和内容。11 条 `stage_init` 也一致，未计入游戏帧。整关样本一至六面 `rank=3`，Extra 为 4，全部 `turbo_mode=1`。七关主批次跳过渲染，另有六面和 Extra 带渲染复测，结果相同，未重复计数。
- `22f33c6` 将 14 个标量加入默认比较，分别为 `options_x/y`、`std_frames`、`total_frames`、`scroll_active`、`shot_level` 与 `score0…7`。日志还写入 `slow_frames`、`slowdown`，这两项需单独解释。
- 主批次七关的 Windows 程序 SHA-256 前缀为 `a83b920bcb0c`，带渲染复测为 `0c3cc9750998`。这些批次来自不同构建，不能把它们当作最后一笔提交重新运行的完整结果。

### 两个计时值

| 关卡 | 游戏帧 | `slowdown` 值不同的帧号（从 0 开始，含两端） | 原版末帧 `slow_frames` |
| --- | ---: | --- | ---: |
| 一面 | 10,669 | 10116–10179 | 4 |
| 二面 | 9,962 | 9409–9472 | 4 |
| 三面 | 13,703 | 13150–13213 | 4 |
| 四面 | 18,146 | 17593–17656 | 4 |
| 五面 | 13,491 | 12938–13001 | 4 |
| 六面 | 14,054 | 13574–13637 | 9 |
| Extra | 25,150 | 14706–14769、24670–24733 | 4 |

**单帧延时 `slowdown`**　DEMO 一致。整关恰好 8 段 × 64 帧，共 512 帧，全部是原版 1、Windows 2。每段前 63 帧记录的 Boss 阶段为 `0xFE`，最后一帧刚切到 `0xFF`。两边的击破爆炸都请求延时 2，见 ReC98 `th04/main/boss/boss.cpp:231` 和 [Boss.cpp](../../Game/Stage/Boss/Boss.cpp#L286)。

原版在 MAIN 404–419 统计耗时并调用 `th04/main/slowdown.cpp`，等待后立即复位到 1。[原版取样点](compare.py#L132) 在后面的 `0xACF7`。[Windows 日志](../../Game/Stage/StageTrace.cpp#L255) 写的是本帧的 `FrameDelay()`，到下次 `BeginTimingFrame()` 才复位。采样时点已能解释这 512 帧。要验证实际等待，应在原版等待前另采延时请求，结合显示扫描计数核对，不能据此删掉爆炸减速。

**累计慢帧 `slow_frames`**　11 段都从 0 初始化。游戏首帧起两侧数值不同，覆盖 121,159 帧，包含上面的 512 帧。四段 DEMO 原版均维持 1，Windows 离线记录均为 0。原版累计的是等待前 VSync 计数已达到阈值的帧。[Windows 离线回放](../../portable/Game.cpp#L187) 刻意排除宿主渲染耗时，以保证输入相同的复跑可重复。[结算评价](../../Game/Original/OriginalFeatures.cpp#L94) 会使用该累计值和有效性条件，实机慢帧与评价仍需另测。不要用离线的 0 推断正常游玩结果。

## 五面画面复核

从三份 `visual.json` 分别累加同一组 13,491 帧的 `rgb` 与 `rgb4`，按 `rgb == 0` 统计完全一致帧。差异像素按帧累计，同一位置在多帧出现会重复计数。

| 批次 | Windows SHA-256 前缀 | 8 位 RGB 差异像素 | 4 位 RGB 差异像素 | 8 位完全一致帧 |
| --- | --- | ---: | ---: | ---: |
| 修复前 | `d1dbe1914318` | 797,932,283 | 398,660 | 1,070 |
| R-2 | `16d9846753e9` | 101,272,228 | 398,660 | 7,086 |
| 补齐背景 CDG | `8d9d4fb66c1a` | 398,660 | 398,660 | 12,469 |

最后一批逐帧都有 `rgb == rgb4`。原来被 4 位比较忽略的颜色差异已经消除。只看 `summary.json` 的 `different_pixels` 会漏掉这次改善。剩余 398,660 个差异像素尚未逐类归因。

**另一个独立问题是五面开场白块。** 原报告中的一份改包 `東方幻想.郷` 为 1,053,177 字节，对照的零售样本为 1,091,830 字节。前者的 `ST04.BB` 解压出 2,079 字节，`ST03B.BB` 只有 1,640 字节，二者声明长度均为 2,048。五面第 5 号遮罩的错位与当时截图相符。遇到类似问题先核对这两个成员和解压长度，不能只凭整包大小判断，也不要用绘制补丁掩盖坏数据。

## 已合入 main 的九笔提交

| 提交 | 范围 | 改动与依据 |
| --- | --- | --- |
| `22f33c6` | 自动对照 | 扩展 [原版解码](../record_dosbox_th04.py#L69)、[Windows 输出](../../Game/Stage/StageTrace.cpp#L245) 和比较字段，覆盖范围见上表。 |
| `049c164` | A-1、A-3、A-5 部分 | [PMD 合成](../../desktop/pmd_synth.cpp) 按零售 `GAME.BAT` 的 PMD86 `/N-` 和 `PMD86.COM` 的 0x15B2、0x3F62，恢复 .M86 的 SSG 与 OPNA 多鼓并发。修正 0x11 衰减方向、静音、节奏初值 48 和 0xE6 下限。补齐 .M26 的 FM3 音效和 `/DF16`。 |
| `4017539` | A-2、A-4、A-5 部分 | [OPNA 混音](../../desktop/opna_chip.cpp) 的 SSG 增益从 1/4 调到 1/2，硬件包络随 BGM 音量变化，增加 23 Hz 去直流滤波并校准六路替代鼓。后续 `0412b8a` 的 ROM 与重采样另计。 |
| `4ae5290` | R-2、R-5 部分 | 关卡颜色按 PC-98 DAC 的高 4 位显示。米弹阴影[绘制时读取色号 9](../../Game/Stage/EnemyBullet/EnemyBullet.cpp#L954)。立绘[初次加载](../../Game/Stage/StageResource.cpp#L442)已经用量化后的 `qpal` 解码，不能仅凭[重绘时的 memcmp](../../Game/Stage/StageResource.cpp#L1226)认定首帧漏量化。 |
| `5cfdd8b` | R-5 背景 | 背景 CDG 同步量化，各关的[第 16 号槽](../../Game/Stage/StageResource.cpp#L735)跟随显示调色板更新。 |
| `9fed9e5` | 一面中 Boss 倒计时 | 可选 Boss 信息根据[卷轴状态](../../Game/Stage/Background/Background.cpp#L321)推算[阶段余时](../../Game/Stage/MidBoss/MidBossStage1.cpp#L270)，属于移植版界面。 |
| `f4fb1a0` | L-1、L-2、L-3、L-5 | 四处原版行为见下表。另将离线回放的耗时统计与宿主渲染速度分开。 |
| `bbfcff8` | F-2、R-7 | 音乐室及高分榜[返回标题](../../Game/SchemeSwitcher.cpp#L46)递增随机种子，见 ReC98 `th04/op/m_main.cpp:660`。练习跳段补齐[背景快照与绘制前更新](../../Game/Stage/StagePractice.cpp#L84)，覆盖五、六面。 |
| `d3c4296` | 转关测试 | [直接从二面播放与连播的比较](../check_replay_transition.py#L68)仅跳过跨关累计的 `total_frames`、`std_frames`。常规原版对照仍比较这两个字段。 |

| 编号 | 移植版位置 | 原版位置 | 边界条件 |
| --- | --- | --- | --- |
| L-1 | [BossStage6.cpp](../../Game/Stage/Boss/BossStage6.cpp#L471) | MAIN 20796–20876 | 追击十字出界当帧仍可被击破，保留音效 3、3,000 分、火花与大 P。 |
| L-2 | [MidBossStage4.cpp](../../Game/Stage/MidBoss/MidBossStage4.cpp#L54) | MAIN 11997–12004 | 第二阶段镜像分支使用 `x <= Sp(192)`，包含中心线。 |
| L-3 | [BossStage2.cpp](../../Game/Stage/Boss/BossStage2.cpp#L116) | MAIN 18510–18511 | 胡桃射线撞墙时写共享弹模板 `BSM_SPEEDUP` 和速度增量 1。 |
| L-5 | [Chara.cpp](../../Game/Stage/Chara/Chara.cpp#L622) | MAIN 6676–6695 | Bomb 第 176 至 225 帧逐帧恢复色号 14。 |

## 排除的疑点与保留项

- **R-1 关首遮罩**　原报告复查 DOSBox-X 第 7、15、63、71 帧后撤回提前一帧的判断。保留 [timer / 8](../../Game/Stage/TextOverlay/TextOverlay.cpp#L146)。
- **L-6 续关 Bomb**　正常流程的 `m_nBombOnMiss` 已绑定初始 Bomb 数，对应 MAIN 3681–3684 的 `credit_bombs`。
- **F-1 新档随机数**　MAIN 591、943 的路径在填充随机环前读取成绩，缺档时推进 20 步有原版依据。不能只按标题程序推断首局种子。
- **F-3 高分榜**　有序的正常成绩表上两种插入方向等价。损坏或乱序的存档不在这一结论内。
- 原报告按约定保留魔理沙激光球轻微右移的视觉差异。移植版选项与练习辅助单列，不把这些功能当作零售版行为。

## 仍需证据的项目

| 编号 | 下一次应验证的情形 |
| --- | --- |
| L-4 | [自机弹尾部重叠](../../Game/Stage/CharaBullet/CharaBullet.cpp#L53)已模拟偏移 106 的背景状态。沿用[第一轮复现](cross-audit-shots.md)，先查正常输入能否写到偏移 100 的 `_tiles_bb_col` 和 107 的 `bg_fade`，再核对读回影响。 |
| R-3 | [对白载入 BFNT](../../Game/Stage/Dialogue/Dialogue.cpp#L223) 的调色板暂存有六面限定。采集其他关卡的 `\l`、`palette_show` 和首张立绘显示帧，区分内存调色板与实际 DAC。 |
| R-4 | [PlaneOR](../../Game/Stage/StageResource.cpp#L1248) 在立绘与[六面 Boss](../../Game/Stage/Boss/BossStage6.cpp#L917)缺少背景索引时可能从相同 RGB 反推出错误色号。需要拿到同色不同索引且 OR 后可见差异的实帧。 |
| R-6 | [HUD 透明格](../../Game/Stage/StageResource.cpp#L590)在色号 0 非纯黑时，分别核对 Bomb 增亮与场地淡出，保留原版 DAC 和像素对。 |
| A-5 余项 | SSG-C 打击乐与第三路旋律的抢占条件，需比对同一段 PMD 的寄存器写入顺序。响度校准不代表波形逐样本一致。 |
| F-4 | MAINE 1594–1645 在 `skill >= 1,500,000` 时的 SI 初值待实测。[当前评价](../../Game/Original/OriginalFeatures.cpp#L112)暂保留第 0 行。 |

## 如何复核

原报告另记载 Windows 与 round2 编译零警告，round2、129 项 Python、4 项 Node、归档导入、7 项录像转关、10 项 live/practice TST4 及六面终态检查通过。这些属于当时的验证记录。本次整理重跑了 129 项 Python 测试，未重跑全部构建和运行时测试。

新采集按[工具说明](README.md)执行。对已解码的单段日志，在仓库根目录运行以下 Python 片段，将 `d` 指向同批次的结果目录。只统计游戏帧，初始化记录另核。原版程序、资源和采集文件留在本机。

```python
import json, sys
from collections import Counter
from itertools import zip_longest
from pathlib import Path

sys.path[:0] = ["tools/audit", "tools"]
import compare

d = Path("traces/REPLACE_WITH_ONE_RESULT")
counts = Counter()
with (d / "trace.jsonl").open("rb") as pc, (d / "demo.jsonl").open("rb") as win:
    for x, y in zip_longest(pc, win):
        assert x is not None and y is not None
        a, b = json.loads(x), json.loads(y)
        assert (a["demo_num"], a["frame"], a["type"]) == (b["demo"], b["frame"], b["type"])
        diff = list(compare.compare(a, b))
        if a["type"] == "stage_init":
            assert not diff and all(a[k] == b[k] for k in ("slow_frames", "slowdown"))
            continue
        counts["frames"] += 1
        counts["different_frames"] += bool(diff)
        for k in ("slow_frames", "slowdown"):
            counts[k] += a[k] != b[k]
print(counts)
```
