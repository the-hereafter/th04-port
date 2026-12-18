# 第六、七轮交叉审计 · 流程、成绩与演出

审计起点为 main `79c1329`、classic `d0ef6a8`。两分支共用修正。对照 [OpenTouhou TH04](https://github.com/Cirno-Labs/opentouhou/tree/9277c99a0d0b73338b1c72b50a6710bef6f08076/src/th04)，按 [ReC98 GAME=4](https://github.com/nmlgc/ReC98/tree/b6ba5b0a529edbb31efdf8c0e939263804f8ee47) 和零售版采集判定。下文 MAIN、MAINE 分别指该版本的 th04_main.asm、th04_maine.asm。帧数按每个分支单独统计。

## 第六轮

- **初始榜单**。原版以个位为第 0 位，第一名在第 5 位写 1，其余九名在第 4 位依次写 9 到 1。移植版内部以 10 分为单位，旧默认值放大了十倍。已改为显示 100,000 到 10,000 分。第十名同分可入榜，9,990 分不可入榜。依据为 `th04/formats/scoredat/recreate.cpp`、`th04/hiscore/view.cpp` 和 OpenTouhou 的 `assets/loaders/saves.c`。
- **续关个位和排名**。`th04/main/score[bss].asm` 把 `_continues_used` 与 `_score[0]` 放在同一地址。续关前登记分数，续关后保留并增加个位，清除其余位和待入账分数。现在 HUD、续关登记、姓名输入、同分比较、原版榜单导入和保存均保留该位。参见 MAIN 3675–3691、4290–4305，`th04/main/hiscore.cpp` 23–85，`th04/main/scoreupd.asm` 267–295 和 MAINE 1687–1850。
- **评价页分数**。MAIN 3720–3729 复制全部八位到 `score_last`，MAINE 904–930 读取显示。已修复评价时把个位还原成零的问题。
- **兼容性**。[存档实现](../../Game/GlobalVariableAndStatistics.cpp) 保持每行 15 字节。八个名字字符和结束符之后，原来固定为零的第十个字节保存个位。实测新建档、含 100,003 分的测试用 GENSOU.SCR、含 876,540 分的 1500 字节旧存档均可读入并重复保存。原有成绩不重新换算，旧版未写入的个位无法追回。
- **结算和跨关**。按 MAIN 24783–25179 和 `th04/main/boss/boss.cpp` 检查分项加和、点道具乘数、残机和续关折扣、难度倍率、超时、Bomb 增加和动态难度。测试覆盖 4 种初始残机、4 种续关次数和 5 档难度的 80 个组合，分别检查成功和超时，保留每步整数截断。继续验证待入账分数跨关加残、连播与直接选关的累计失误和 Bomb 次数。
- **分支条件**。按 `th04/end/entry.cpp`、`th04/m_char.cpp` 455–466、`th04/hiscore/view.cpp` 485–504 检查普通结束、五面 Easy 或续关、六面失败、正常通关、Extra、评价与庆祝图顺序。正常规则下 Extra 可用机体按 Normal 至 Lunatic 的角色和射击类型决定。main 的手动解锁功能单独保留。
- **输入、速度与特殊流程**。对照 `th04/hardware/input_s.asm`、`input_w.cpp`、`th04/main/pause.asm`、`th04/main/bullet/update.cpp` 和 OpenTouhou 的 pause、gameplay。测试慢速临界弹数 24 + 动态难度 + 8 × 难度，区分奇偶帧和 Turbo。复核暂停松键、DEMO 退出、重开与练习状态。main 增加的暂停菜单项、快照、thprac 和录像功能沿用项目规则。

## 第七轮

- **结局等待**。原先音乐加载失败或没有音频设备时仍等待 PMD 小节，可能永久停在结局或 Staff Roll。现在有可用小节时仍按音乐推进，无可用小节时走脚本的无音乐等待。参见 `th03/snd/delaymea.cpp` 和 MAINE 710–805。四机体各好坏两条脚本都能进入并结束 Staff Roll。无音乐测试经过 11 个切换点、两页、15 次溶解，合计 3,955 次更新。另用 STAFF.M26 和 STAFF.M86 离线合成，两者都推进到第 48 小节。
- **结局输入**。按 `th04/hardware/input_s.asm` 107–153，Shift 独立采样，Ctrl 不进入 `key_det`。修正 Ctrl 会确认文字或阻塞松键的问题。保留游戏中的快进功能。
- **Beep 音效**。以前 FM 与 Beep 都送入 MIKO.EFC。按 `th04/snd/load.cpp` 25–37 及 master.lib 的 bgm_read_sdata、bgm_sound、bgm_timerhook、bgm_effect_sound，新增 [MIKO.EFS 读取和 PC-98 蜂鸣器合成](../../desktop/efs_beeper.hpp)。使用 10 MHz 系机型的 2,457,600 Hz 时钟和 2458 分频，每 20 个中断的第 4、8、12、16 个更新音高。共用 Windows 和 AudioWorklet 的实现，FM 路径继续使用 EFC。15 个音效在 44.1 kHz 和 48 kHz 均有输出，另测静音及浏览器隔离播放。音频验证覆盖声源选择、输出和时序，未做模拟电路的逐采样比对。
- **背景、特效和对话**。复核滚动、地图块写入、BB 蒙版、Boss 背景、调色板、闪白、火花、击破和奖励提示。参照 `th04/main/tile/set.cpp`、`th04/dialog.cpp`、`th04/cutscene.cpp` 以及 OpenTouhou 的 background、dialogue、cutscene、staff_roll。运行时覆盖五六面两角色立绘调色板、暂停及对白重复绘制、特效混合和音乐室蒙版。main 另逐语言检查每种语言 301 个对话框。

## 复测及范围

| 修正 | 针对性复测 |
| --- | --- |
| 初始榜单 | 37 条路线 254,784 帧。新建榜首、第十名和同分位置断言通过。 |
| 续关个位 | 续关及一、五、六面共 41,567 帧。前后相差 1 分的排序和保存重读通过。 |
| 音乐等待 | Easy 五面、Normal 六面、六面失败、Extra 共 54,636 帧，另跑完整无音乐结局。 |
| Beep | 一、二面共 20,631 帧，另检查两种采样率及两分支浏览器音效。 |
| Ctrl、评价页 | 结局松键和确认分别断言。续关、Easy 五面、六面失败共 16,060 帧。 |

每项均保留对应的 [运行时回归测试](../round2_runtime.cpp)。常规路线有 37 条，另按[第五轮记录](cross-audit-attacks.md)重采 6 条。43 条合计 329,057 帧，零售版已映射逻辑字段无差异。部分问题只有在空白榜单、带个位的成绩、结局或设备不可用时才触发，常规路线原本就相同。

画面回归采用原版高分文件、固定输入、字库和显示时钟。8 条路线 121,409 帧与已有 Windows 基线一致。该测试不覆盖新建榜单的预期变化，也不表示 PC-98 全屏逐像素相同。两分支从六个起点重播同一通关录像均为 118,615,940 分。两个分支分别通过 128 项 Python 测试、th04-round2、check_parity_runtime.py 和浏览器冒烟测试。main 另通过 Windows 快照测试。

本轮结束常规交叉审计。未穷举随机数、同帧事件组合、全部音频设备及所有显示时序。后续有稳定复现样本时，优先增加对应输入或边界测试。
