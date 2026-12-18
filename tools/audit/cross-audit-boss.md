# 第四阶段交叉审计 · 敌机脚本、中 Boss 和 Boss

起点为 main `274c315`、classic `b44e812`。从 [OpenTouhou 的 TH04 实现](https://github.com/Cirno-Labs/opentouhou/tree/9277c99a0d0b73338b1c72b50a6710bef6f08076/src/th04) 的 enemy_pool.c、midboss/、boss.c 和 boss/ 找线索，依据 [ReC98 的 th04_main.asm](https://github.com/nmlgc/ReC98/blob/b6ba5b0a529edbb31efdf8c0e939263804f8ee47/th04_main.asm) 和同一版本 GAME=4 源码判定。下文 MAIN 后为行号，逻辑帧从 0 开始。数据均按单个分支统计。

## 在原版复现的差异

二、三面中 Boss 的最后一次更新仍会把自己的坐标写给灵梦 A 的追踪弹。原版每帧先处理自机和自机弹，再处理敌机、中 Boss 和 Boss（MAIN 374–383），所以这一坐标决定**下一帧**发射的追踪弹瞄准谁。旧实现先退出函数，恰在下一帧开火时，两颗子弹会直线上飞并少消耗两次随机数。即使不再开火，后续敌机也会在不同的位置出现。

| 路线 | 中 Boss 最后一次更新 | 开火帧 | 随机环下标，修前 → 原版 | 首弹速度，修前 → 原版 | 首个后续敌机横坐标差异 | 差异帧，修前 → 修后 |
| --- | ---: | ---: | --- | --- | --- | ---: |
| [二面](../../Game/Stage/MidBoss/MidBossStage2.cpp#L132) | 4480 | 4481 | 191 → 193 | (0, −192) → (60, −183) | 帧 4500，1722 → 5781 | 60 → 0 |
| [三面](../../Game/Stage/MidBoss/MidBossStage3.cpp#L112) | 2905 | 2906 | 184 → 186 | (0, −192) → (182, 60) | 帧 2950，5814 → 97 | 60 → 0 |

坐标和速度都用原版的 1/16 像素单位。两段采集均在开火后观察 60 帧，差异持续至采集结束，无法从这两个数字推断整关受影响的帧数。两段在原版都是中 Boss 撤退，三面击破动画结束的路径另用运行时测试验证。

修正依据为 MAIN 11627–11630、11832，10730–10733、10756–10758、10911，以及 [midboss_defeat_update](https://github.com/nmlgc/ReC98/blob/b6ba5b0a529edbb31efdf8c0e939263804f8ee47/th04/main/midboss/defeat.cpp#L45-L72)。在退出判断前发布坐标，移除对象和恢复道中刷怪仍在原帧完成。四面已有对应处理。一面仅在特定攻击阶段写目标，Extra 没有沿用此规则。

### 重现步骤

在仓库根目录执行。需要已配置的 DOSBox-X 采集版、原版目录及 Windows 可执行文件。下面的 Python 片段使用现有采集器的输入格式，只生成两份按键计划。每次采集请使用新的输出目录。

```python
from pathlib import Path
import sys
sys.path.insert(0, "tools/audit")
from capture_stage import encode

out = Path("build/midboss-exit")
out.mkdir(parents=True, exist_ok=True)
for stage, frame in ((2, 4481), (3, 2906)):
    keys = [0] * (frame + 60)
    if stage == 2:
        keys[4370:4382] = [8] * 12
    keys[frame] = 32
    cfg = dict(stage=stage-1, rank=1, player=0, shot=0, lives=6,
               bombs=3, power=128, turbo=1, seed=318)
    (out / f"s{stage}.plan").write_bytes(encode(cfg, keys, False))
```

```powershell
foreach ($n in 2,3) {
    $base = "build/midboss-exit/s$n"
    python -B tools/audit/capture_stage.py ../th04-recorder-kit/GENSO "$base-source" --stage $n --plan "$base.plan" --logic-only
    python -B tools/audit/run_stage.py "$base-source" "$base-port" --exe build/th04-port.exe --logic-only --skip-render
}
```

二面共 4,541 帧，三面共 2,966 帧。修复后各自的 `logic.json` 中 `affected` 为空。满火力、残机数和种子是为稳定复现设定的初始条件，进入关卡后只输入按键。两段均未修改零售程序的中 Boss 状态或随机数。

## 逐项修正及复测

| 顺序 | 修正 | 证据及复测 |
| --- | --- | --- |
| 1 | [敌机脚本](../../Game/Stage/Enemy/Enemy.cpp#L454) 的 0x25、0x27 在写回发弹角度、速度时按字节回绕。 | MAIN 12884、12917。定向测试覆盖 2 − 7 → 251、1 − 2 → 255 和反向回绕。七份 STD 共 110 份敌机脚本，四面、五面、Extra 有角度累加，未见速度累加。实际发射时原有角度掩码已消除这些路线的差别。四面两条、五面和 Extra 共 73,021 帧无新增差异。 |
| 2 | 二、三面中 Boss 最后一帧保留追踪目标。 | 二面、三面和 Hard 二面共 32,771 帧无新增差异。上面两条新增路线修复前各有 60 个差异帧，单独修正此项后均为 0。 |
| 3 | [Boss 通用受伤](../../Game/Stage/Boss/Boss.cpp#L48) 先按完整命中值计分、播放命中音，再按低 8 位扣血及检查阶段结束。练习跳阶段继续使用专用伤害。 | [boss.hpp 26–33](https://github.com/nmlgc/ReC98/blob/b6ba5b0a529edbb31efdf8c0e939263804f8ee47/th04/main/boss/boss.hpp#L26-L33)、[boss.cpp 89–102](https://github.com/nmlgc/ReC98/blob/b6ba5b0a529edbb31efdf8c0e939263804f8ee47/th04/main/boss/boss.cpp#L89-L102)、MAIN 7235–7241。构造 256、257 点伤害，分别扣 0、1 点血。常规自机火力未观察到该溢出。随后重跑全部原有路线和两条新增路线。 |

## 其他核对与范围

- 复查了敌机移动与出界、脚本循环、自动发射、碰撞和掉落。中 Boss 出场帧为一面 3100、二面 2600、三面 1600、四面 2800 和 5600、Extra 5400。五六面无中 Boss。见 MAIN 25743–26038、12427–12441。
- [运行时测试](../round2_runtime.cpp) 覆盖 Boss 超时不掉物、不消弹，正常阶段击破消弹并掉落五件。火力 123、124、127、128 分别检查含大 P、全小 P 和全点道具三个区间。60 单位奖励按 16 位乘法得到 11264 内部分，数字提示消耗 120 次随机数，五件掉落再消耗 10 次。见 th04/main/boss/boss.cpp 114–193 和 th04/main/midboss/defeat.cpp 23–42。
- 各分支原有 37 条路线的 254,784 帧与零售版采集字段一致，轨迹与旧基线相同。新增 2 条路线的 7,507 帧与本次 DOSBox-X 采集一致。共 39 条路线、262,291 帧。新增路线仅对照逻辑。
- 各分支的 8 条画面路线共 121,409 帧，渲染文件散列与既有 Windows 基线一致。每个分支从六个起点重播同一份六面通关录像，均以 118,615,940 分结束。
- 本轮侧重出场、目标、伤害、阶段边界和击破结算。现有路线没有覆盖每个攻击的全部难度、击破时机、随机分支与超时路径。
