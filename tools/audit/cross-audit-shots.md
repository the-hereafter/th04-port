# 第一阶段交叉审计　自机射击与转关

基线为 main 01aa8de 和 classic 6685af0。用 [OpenTouhou 的自机弹分配器](https://github.com/Cirno-Labs/opentouhou/blob/9277c99a0d0b73338b1c72b50a6710bef6f08076/src/th04/shot_pool.c#L236-L268) 找线索，用 ReC98 的 TH04 代码和零售版 MAIN.EXE 的逐帧快照判断实际行为。本文的帧号从零开始。

## 普通开局能写过第 68 个槽位

两条路线都从 Extra 灵梦 B、3 残机、2 Bomb、1 火力开始。测试程序固定随机种子，自动生成移动、射击和 Bomb 按键，再将按键固定后交给原版独立运行。火力靠拾取道具升到 128。没有修改弹池、敌人或关内火力。这能证明正常规则允许触发，不能据此推算玩家遇到的频率。

| 种子 | 帧数 | 写入的逻辑帧和累计额外记录数 |
| --- | ---: | --- |
| 318 | 8,250 | 8195 → 1，8213 → 2 |
| 546698842 | 8,350 | 8158 → 2，8224 → 3，8230 → 4，8302 → 6，8320 → 7 |

[shots_add.asm](https://github.com/nmlgc/ReC98/blob/b6ba5b0a529edbb31efdf8c0e939263804f8ee47/th04/main/player/shots_add.asm#L6-L20) 每检查一项就前移指针，只有跳过已占用项时才增加计数。一次齐射最多 11 发，至少要在有效池内分配一发才能越过末尾。移植版保留 68 个参与移动、绘制、判定的槽，另用有界存储接收至多 10 条写入。全部 68 个槽都被占用时仍会立即失败。

[原版布局](https://github.com/nmlgc/ReC98/blob/b6ba5b0a529edbb31efdf8c0e939263804f8ee47/th04_main.asm#L30375-L30397) 中自机弹从 DS+B55E 开始，每项 18 字节，额外写入从 DS+BA26 开始。第二条路线第 8302 帧，原版蒙版色字节从 15 变成 37，六面背景状态从 0 变成 8。第 8320 帧写到前三个背景图形。这发生在 Extra 道中，六面背景没有运行。两条路线修复前后的既有逐帧逻辑字段完全一致，包括分数、随机数和正常自机弹。未观察到额外伤害。

[分配实现](../../Game/Stage/CharaBullet/CharaBullet.cpp) 仅在六面 Boss 存在时把对应写入应用到活动的背景状态和图形。六面实战是否可触发仍未证实，重叠字段有构造测试。DOS 函数指针、显存段地址和异常蒙版颜色引起的渲染破坏不在模拟范围内。随附检查只解码固定路线中确实由弹记录写入的字段，不能直接将其他关的背景数据当作自机弹。

## 复现 7 条写入

在仓库根目录运行。按 [采集说明](README.md) 准备 DOSBox-X 采集版、Windows 可执行程序和自己的 GENSO 目录。两个输出目录需尚未创建。随附的 [输入计划](extra-reimu-b-tail.plan) 仅含初始参数和按键。

```powershell
python -B tools/audit/capture_stage.py ../th04-recorder-kit/GENSO build/tail-original --stage 7 --plan tools/audit/extra-reimu-b-tail.plan --logic-only
python -B tools/audit/run_stage.py build/tail-original build/tail-port --logic-only --skip-render
python -B tools/audit/check_shot_tail.py build/tail-original build/tail-port
```

普通对照覆盖了 215,299 条有效自机弹记录。最后一步按帧检查初始化快照和 8,350 次更新后的额外记录，包括写入时刻、位置、速度、图案和伤害。两个分支均通过。

## 转关与计数器

- [原版转关循环](https://github.com/nmlgc/ReC98/blob/b6ba5b0a529edbb31efdf8c0e939263804f8ee47/th04_main.asm#L319-L326) 保留上一次有效移动方向和分数滚动步长。前者用于冲突按键的重试，后者影响下一笔得分显示的速度。五条固定路线末帧的待入账分数均为零，步长依次为 15、636、26、26、3280。原先每面初始化直接清零。
- [转关记录](../../Game/Replay.h) 仍占 40 字节。原先命中计数的三个高字节保存方向与滚动步长，旧录像读作零。标志位 3 至 6 保存额外记录数。含尾部占用的新跨关录像可能被旧程序拒绝。main 的快照也使用这份记录。
- [分数更新](https://github.com/nmlgc/ReC98/blob/b6ba5b0a529edbb31efdf8c0e939263804f8ee47/th04/main/scoreupd.asm#L231-L258) 允许最高位超过 9，加残判断按该字节直接比较。拾取 Bomb 和 1UP 时按原版无符号字节递增。过亿仍未拿完加残和持有 255 个道具都是边界情况，未在普通路线观察到。
- 保留 main 的激光环显示调整。它改变绘制坐标，判定仍用原弹道。此次没有改动这处显示行为。

## 回归范围

射击修复后和转关修复后，分别将每个分支与各自的基线比较。37 条路线的 254,784 个逻辑帧和 8 条路线的 121,409 个画面帧哈希均一致。另在二面首帧同时按左右，前一有效方向分别为左、右、无时，横坐标分别变化 +4、−4、0 像素。

两个分支都运行了 th04-round2、check_parity_runtime.py 和各 128 项 Python 测试。main 另做新录、连播、直接选关与旧录像测试。六个起点播放同一份通关录像，终分均为 118,615,940。Web 抽查 540 次更新和 27 个画面样本。固定路线的前后哈希用于发现回归，不能据此证明全部玩法都与原版相同。
