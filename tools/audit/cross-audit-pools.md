# 第二阶段交叉审计　敌弹、道具、随机数和对象池

在 main `01aa8de` 和 classic `6685af0` 上接续第一阶段与幽香立绘修复。用 [OpenTouhou 的 TH04 实现](https://github.com/Cirno-Labs/opentouhou/tree/9277c99a0d0b73338b1c72b50a6710bef6f08076/src/th04) 找差异，以 [ReC98 的 GAME=4 源码](https://github.com/nmlgc/ReC98/tree/b6ba5b0a529edbb31efdf8c0e939263804f8ee47) 和本地零售版的逻辑记录判断。下列原版路径均相对这个 ReC98 版本，MAIN 指 `th04_main.asm`。

## 修复记录

四项均先在两个分支用 [th04-round2](../round2_runtime.cpp) 构造边界状态，观察修复前的断言失败，修复后重跑。尚未在零售版自然游玩路线中复现这四种偏差。表中帧数按单个分支统计，各行有重叠。

| 顺序 | 修正及判据 | 逻辑复测 | 画面复测 |
| --- | --- | ---: | --- |
| 1 | [敌弹图案](../../Game/Stage/EnemyBullet/EnemyBullet.cpp) 在生成时按基础图案加上方向偏移。TH04 在转向、反弹时只更新运动，`bullet_update_patnum` 为空。测试中方向从 16 到 80 再到 48，图案一直为 78。见 `th04/main/bullet/add.cpp` 489–505、`update.cpp` 48–89。 | 一、四、六、Extra 共 68,019 帧 | 六面 14,054 帧 |
| 2 | [消弹末帧](../../Game/Stage/EnemyBullet/EnemyBullet.cpp) 在倒计时归零前跳过碰撞和普通小弹绘制列表。原来只跳过碰撞，尚未消退完的小弹可能被登记到普通列表中。见 `th04/main/bullet/update.cpp` 323–325、366–374。 | 二、五面共 23,453 帧 | 二面 9,962 帧 |
| 3 | [特殊弹共享参数](../../Game/Stage/EnemyBullet/EnemyBullet.cpp) 在发弹拦截前写入。MAIN 26705、26801 先写共享字节再调用发弹函数，`th04/main/bullet/add.cpp` 228–250、568–578 才检查消弹等条件。测试让一轮转向弹被拦截，已有加速弹仍读取新值 3，速度从 48 到 51。 | 四、五、六、Extra 共 70,841 帧，随后全量复测 | 全量复测 |
| 4 | [分数提示](../../Game/Stage/PopupNumber/PopupNumber.cpp) 的白、黄两组各 200 槽。由拾取、消弹和击破调用方指定组别，绘制时才按索引 15 或 11 查色。旧实现用蓝色分量猜组别。测试让黄色槽的蓝色分量变为 255，连续 201 个黄色提示不再挤掉白色提示。见 MAIN 25477–25482、`th04/main/midboss/defeat.cpp` 11–21、`th04/main/pointnum/add.asm` 8–56 和 `render.asm` 8–39。 | 全量复测 | 全量复测 |

## 分配和回收核对

| 对象 | 核对规则 | ReC98 位置 |
| --- | --- | --- |
| [敌弹](../../Game/Stage/EnemyBullet/EnemyBullet.cpp) | 普通小弹 240、图像弹 200，分别从高槽向低槽找空位。待回收槽仍占位。角度与速度都随机的弹只为成功分配的槽取数，先角度后速度。核对延迟出弹、擦弹后才可命中、消弹计分与奖励上限。 | `th04/main/bullet/add.cpp`、`update.cpp` |
| [道具](../../Game/Stage/Item/Item.cpp) | 32 槽正向扫描。普通敌机的掉落轮次先推进，Boss 先取位置再尝试放入。死亡掉落先抽两个不同位置，第二个虽不用仍消耗随机数。找到空槽后才为非大 P 抽类型，最后一命改成满火力也保留这次抽取。检查了吸附、释放、出界、拾取及回收。 | MAIN 25170–25262、25513–25703，`th04/main/item/miss_add.asm`、`th04/main/boss/boss.cpp` 134–170 |
| [随机数](../../Game/Original/OriginalFeatures.cpp) | 反向填充 256 字节，游标归零，随后取掉落轮次与 96 个火花初始角。读一个字只前进一字节，游标 255 时高字节为 255。核对开局、转关和本表所列消费者。 | MAIN 943–948、25174，`th03/math/randring_fill.asm`、`th04/math/randring.inc`、`th04/main/sparks.asm` |
| [敌机](../../Game/Stage/Enemy/Enemy.cpp) | 32 槽，满池不抽随机坐标或自动射击计时。复用时保留槽内弹图编号。检查击破动画和下一次更新释放。 | MAIN 16850–16945、17047–17210 |
| [火花](../../Game/Stage/SparkEffect/SparkEffect.cpp) 和道具光圈 | 96 个火花、8 个道具光圈，遇忙槽仍推进游标。随机火花在忙槽不取速度，固定圆形火花不消耗环形随机数。 | `th04/main/spark_a.asm`、`sparks.asm`、`item/splash_u.cpp` |
| [普通圆环](../../Game/Stage/Circle/Circle.cpp)、[聚弹圈](../../Game/Stage/GatherEffect/GatherEffect.cpp)、[粗激光](../../Game/Stage/Laser/Laser.cpp) | 两类圆环各 16 槽，先标记移除，下次更新释放。聚弹发射时使用移动后的中心。粗激光 2 槽，分配首个空位，缩至半径 1 时立即释放。 | `th04/main/circle.cpp`、`gather.cpp`，MAIN 13446–13585 |
| [分数提示](../../Game/Stage/PopupNumber/PopupNumber.cpp) | 分组循环覆盖。更新时记录可见槽，后续同帧新建的提示不能直接追加到这份列表。 | `th04/main/pointnum/add.asm`、`inv_upd.asm`、`render.asm` |

## 回归结果与范围

- 两次全量逻辑复测分别在第 3 和第 4 项之后执行。每个分支每次 37 条路线、254,784 帧。逐帧比较零售版采集字段的散列，并检查导出文件与本轮之前的基线。均无差异帧、缺帧或多帧。
- 画面基准为各分支已验证的 Windows 渲染记录，固定输入、显示时钟和字库。每次全量覆盖 8 条路线、121,409 帧。逐帧文件与基准的 SHA-256 一致，本轮未引入新的画面变化，不能推导出与 PC-98 全屏像素相同。
- 两个分支均运行 `th04-round2` 和 `check_parity_runtime.py`。main 的 Web 构建在平滑开关两种状态下各回放 540 帧。
- 本轮没有穷举每个 Boss 分支、所有种子和异常脚本。逐帧记录也不包含全部临时变量与绘制列表。池满、同色调色板和短消弹等边界以定向测试为准。自机弹分配见[第一阶段](cross-audit-shots.md)。
