# OpenTouhou 工作流研究 · 第一阶段

后续实现与实测见[原版路线与源码覆盖](coverage.md)。下文记录接入前的工具状态，包括当时无法检测的 `slowdown`。新增的等待前采样需要重新采集，旧数据没有这项证据。

本次固定 [OpenTouhou aa0d12a](https://github.com/Cirno-Labs/opentouhou/tree/aa0d12aa420829af448219938598deb579afa66a)、th04-port 工具 `8b53c15`，复测 Windows Main `9dd3e96` 和 Classic `67f6345`。这份笔记讲验证方法。原版行为以版本匹配的零售程序为准，ReC98 GAME=4 用于解释，OpenTouhou 用于寻找线索。没有取得对方的完整案例集，没有复跑对方的 TH04 整套游戏，无法给出两项目的准确率排名或全程序字节一致的证明。

**建议保留现有 DOSBox-X 和对象槽比较器，先补测试覆盖率与用例管理。** 同时保留三种不同的结果。原版两次采集相同说明输入可重复，移植版与原版的观测相同说明这条路线的这些结果吻合，重构前后日志相同说明保住了既有行为。即使三项都通过，也可能漏掉未触发的分支或未采集的结果。

## 1. 跟踪一条用例

以从启动进入 Normal 灵梦 A、搜索操作、录成用例为例。下面是按源码跟踪的数据流。上游链接固定到同一提交。

| 环节 | OpenTouhou 实际做法 | th04-port 可以接在哪里 |
| --- | --- | --- |
| 表达意图 | [计划和菜单展开](https://github.com/Cirno-Labs/opentouhou/blob/aa0d12aa420829af448219938598deb579afa66a/replay/th04/recorder.c#L40-L154)把难度、选人、选武器和退出流程展开为按键与场景等待。计划可表达希望走的路径 | [route_matrix.py](route_matrix.py#L12-L49) 已有初始条件与预期出口。为它加目标事件和超时，在全流程路线中用场景等待替代固定秒数 |
| 找到一条输入序列 | [搜索器](https://github.com/Cirno-Labs/opentouhou/blob/aa0d12aa420829af448219938598deb579afa66a/replay/recorder/steps/search.c#L19-L41)在本地移植版上试按键组合，保留有希望的前缀，改变后续操作，前瞻评估。TH04 的 [保存函数](https://github.com/Cirno-Labs/opentouhou/blob/aa0d12aa420829af448219938598deb579afa66a/replay/th04/recorder.c#L337-L346)输出带固定时钟声明的输入脚本 | [th04_controls](th04_stage.inc#L12-L49) 已能根据原版对象位置引导。保留它，新搜索器只生成候选输入。记录生成器版本、预算、搜索种子及独立的游戏种子 |
| 固化输入 | 搜索结果可在 DOSBox 后端重新采集。[采集工具](https://github.com/Cirno-Labs/opentouhou/blob/aa0d12aa420829af448219938598deb579afa66a/tools/harness#L470-L525)先写临时文件，成功且产物非空才替换用例 | [route_matrix.py](route_matrix.py#L75-L93) 已在第二次原版运行关闭引导并冻结按键。保留双采，把成功条件再加上目标确实被触发。复采失败保留旧基准与失败证据 |
| 还原环境 | [原版启动](https://github.com/Cirno-Labs/opentouhou/blob/aa0d12aa420829af448219938598deb579afa66a/replay/th04/dosbox_main.c#L8-L39)使用指定镜像的写时复制层，屏蔽既有配置和榜单，再按需装入样本，启动驱动和 OP。移植端[隐藏同名文件并关闭粗体修正](https://github.com/Cirno-Labs/opentouhou/blob/aa0d12aa420829af448219938598deb579afa66a/replay/th04/native_port.c#L39-L45) | 继续用临时工作目录和文件摘要。区分原版默认、新建成绩、已有成绩。Classic 做参考，Main 分开测原版选项组合与增强选项。检查开关实际生效值 |
| 采集原版 | [TH04 的程序表及采样点](https://github.com/Cirno-Labs/opentouhou/blob/aa0d12aa420829af448219938598deb579afa66a/replay/th04/dosbox_port.c#L18-L64)分别识别 OP、MAIN、MAINE。程序变化后重新取数据段，按作用域读进程与驻留数据。[采样代码](https://github.com/Cirno-Labs/opentouhou/blob/aa0d12aa420829af448219938598deb579afa66a/replay/th04/dosbox_port.c#L170-L251)处理未设难度和无效结局类型等约定 | [单关采集](th04_stage.inc#L128-L175)保留。另建跨程序事件表，优先记录输入轮询、进入与退出关卡、续关和进入 MAINE 时的携带状态。先核实每个程序的版本与地址 |
| 回放对照 | 两个后端声明同一份 [字段表](https://github.com/Cirno-Labs/opentouhou/blob/aa0d12aa420829af448219938598deb579afa66a/replay/th04/fields.h)，共 57 个 U32，[通用驱动](https://github.com/Cirno-Labs/opentouhou/blob/aa0d12aa420829af448219938598deb579afa66a/replay/harness/driver.c#L680-L691)提交记录，[比较器](https://github.com/Cirno-Labs/opentouhou/blob/aa0d12aa420829af448219938598deb579afa66a/replay/harness/compare.c#L68-L139)捕获首个不一致和缺行、多行 | [compare.py](compare.py#L193-L262) 已对标量、对象槽、Boss 私有值和顺序做更细的比较。增加字段版本与采样时点说明，保留首处分歧、后续受影响总量及新增与消除的差异 |
| 归档与复跑 | [用例格式](https://github.com/Cirno-Labs/opentouhou/blob/aa0d12aa420829af448219938598deb579afa66a/docs/REPLAY.md#L812-L859)把清单、输入和按计算事件排列的状态封入 ZIP，可附计划。画面按需另存。帧数和状态行数分开记录 | 复用现有 `stage.bin`、`capture.json`、`repeat.json`、`run.json`、`logic.json`。只需增加一个索引，原始内存和画面保存在本地，按摘要引用，避免每条用例复制大型录像 |
| 找空白 | [coverage 任务](https://github.com/Cirno-Labs/opentouhou/blob/aa0d12aa420829af448219938598deb579afa66a/replay/justfile#L120-L137)清理旧计数，跑整个案例目录，再[按源码行覆盖率排序并列出未执行函数](https://github.com/Cirno-Labs/opentouhou/blob/aa0d12aa420829af448219938598deb579afa66a/tools/coverage_report#L27-L78) | 做独立的 Windows 覆盖率构建。把路线、代码和已核对变量关联起来。另统计条件分支，这是我们拟追加的工作 |

### 时钟与输入是最容易照搬错的部分

[TH04 描述](https://github.com/Cirno-Labs/opentouhou/blob/aa0d12aa420829af448219938598deb579afa66a/replay/th04/harness.c#L13-L25)标有 60 Hz。[DOSBox 一帧的开始](https://github.com/Cirno-Labs/opentouhou/blob/aa0d12aa420829af448219938598deb579afa66a/replay/dosbox/dosbox.c#L341-L357)先设置输入，只有时钟推进到 VSync 才提交状态行，随后触发中断。移植侧在 [VSync 事件](https://github.com/Cirno-Labs/opentouhou/blob/aa0d12aa420829af448219938598deb579afa66a/replay/th04/native_port.c#L122-L148)提交状态，并可重放帧时刻、时间原点和扫描输出时刻。[PC-98 时钟](https://github.com/Cirno-Labs/opentouhou/blob/aa0d12aa420829af448219938598deb579afa66a/src/pc98/vsync.c#L5-L18)用相位累加器筛出 VSync。[TH04 等待逻辑](https://github.com/Cirno-Labs/opentouhou/blob/aa0d12aa420829af448219938598deb579afa66a/src/th04/wait.c#L12-L49)又维护程序计数器。这里的 60 不能用来改我们的游戏逻辑帧率，也不能把一个状态行直接当成一次关内更新。

现有工具在 MAIN 的 `0xAB9E` 记录关卡初态，`0xACF7` 记录游戏帧，与 Windows 的 `FinishFrame` 对齐。[run_stage.py](run_stage.py#L15-L27)还会读原版初态，并在阻塞等待中模拟射击。因此单关回放可验证从这一状态起的演进，无法验证这个初态是在上关正确产生的。全流程测试需从冷启动开始，只提供外部输入、约定环境和初始文件，不在转关时重新导入原版状态。

建议为一次会话同时记录程序序号、场景、输入轮询序号、VSync 序号、关内逻辑帧及采样位置。阻塞对白和暂停允许多次轮询，没有对应逻辑更新时也保留事件。程序切换先比较上一个出口及下一个入口，缺少事件立即报错，禁止自动挪帧掩盖时序偏差。

固定时钟用于控制变量。另留正常模拟时钟路线验证等待、慢速和输入。用原版扫描时刻驱动的画面对照只验证给定时钟下的结果。时序自身需要独立运行验证。对 [已知的计时口径差异](cross-audit-20261225.md#两个计时值)，分别采等待前请求、实际经过的扫描数、等待后复位值，先以 Boss 击破爆炸作正例。累计慢帧还需核对影响结算的读点。

## 2. 哪些策略适合寻找未知偏差

上游 [搜索策略](https://github.com/Cirno-Labs/opentouhou/blob/aa0d12aa420829af448219938598deb579afa66a/replay/recorder/steps/search.c#L797-L884)会选择和修正操作前缀，Linux 可用 [进程快照](https://github.com/Cirno-Labs/opentouhou/blob/aa0d12aa420829af448219938598deb579afa66a/replay/recorder/snapshot.c#L142-L176)加速，另有从头重放路径。[TH04 进度计算](https://github.com/Cirno-Labs/opentouhou/blob/aa0d12aa420829af448219938598deb579afa66a/replay/th04/recorder.c#L190-L324)按阶段变更、同阶段有效掉血、限时阶段存活等指标评估局面。换阶段时不把回血当伤害，梦月到幻月也不会因阶段号回绕倒扣进度。对方甚至[单测搜索评分](https://github.com/Cirno-Labs/opentouhou/blob/aa0d12aa420829af448219938598deb579afa66a/tests/th04/test_th04_recorder.c#L63-L302)，检查无敌刷分、续关、已判定死亡和可挽救中弹。

可以直接借鉴的是把**目标写成可检查的事件**。例如要验证某招超时，要求出现对应阶段、到达阈值前一帧、触发超时并走到指定下一阶段。只打通这一面不算命中。一般通关搜索倾向少死、快打掉 Boss，会主动绕过我们想检查的路径。分三类搜索更适合本项目。

- 走得远。按过关、阶段推进、有效伤害或限时生存评估，用现成的引导和真人操作提供起点。
- 触发边界。指定一次失误、判定帧前后 Bomb、续关、道具池满时再掉落、Boss 击破与超时同帧等条件。选择未达成目标时最接近的前缀。
- 缩短复现。找到分歧后只改输入，删减冗余按键并保留首次分歧对应的阶段、对象、字段和方向。进程快照仅供搜索加速，最后从原定起点独立重跑，不能拿快照代替原版证据。

优先做轻量搜索。从已有路线分岔，在目标前一小段改变射击、停火、方向和 Bomb 时机。搜索结果经原版双采确认后再进入基准库。移植版走到目标、原版没有走到时先找第一处分歧，不丢弃这条失败样本。保留原始按键和被游戏接受的按键，分别检查输入优化前后的效果。

## 3. 在本机验证了什么

### 3.1 历史路线普查

重新逐行读取 [R10](fix-results-r10.md) 留存的原版解码日志。用 `traces/r10-final` 32 条、`r10-more` 4 条、`r10-paired` 1 条。按每个目录的 `run.json` 识别开局条件，逐条跳过 `stage_init`，要求帧号连续并等于 `logic.json` 的长度。没有把复采和重绘重复计入。统计的是当时采样点看到的状态，没有重新执行这 37 条原版路线。

| 关卡 | 路线 | 游戏帧 | 出现过 boss_state 的路线 | 出现过非零 miss_time 的路线 |
| --- | ---: | ---: | ---: | ---: |
| 一面 | 20 | 47,001 | 3 | 2 |
| 二面 | 2 | 19,068 | 2 | 1 |
| 三面 | 2 | 26,751 | 2 | 2 |
| 四面 | 3 | 51,033 | 3 | 0 |
| 五面 | 2 | 24,517 | 2 | 0 |
| 六面 | 3 | 28,170 | 2 | 2 |
| Extra | 5 | 58,244 | 2 | 2 |
| 合计 | 37 | 254,784 | 16 | 9 |

- 全部 37 条开局 `turbo=1`。一面包含 16 条仅 950 帧的开局组合。仅 `continue` 有非零续关计数。14 条出现过 `bombing`，8 条出现过非零 `input_shift`。这里计路线，不计事件次数。
- 四、五面已有 Boss 样本，但这批日志没看到非零死亡计时。优先补一次确实进入死亡、重生和无敌结束的操作，配一条相邻帧 Bomb 成功挽救的路线。先验证五面死亡前后是否影响转关携带值。
- 按 [对象表](compare.py#L14-L49)统计，帧末敌弹最多 440/440，敌机 26/32，道具 21/32，自机弹 64/68。峰值不能证明分配失败分支是否执行过。即使看到 440 发，也不知道同一帧是否还有下一次申请。反过来，[Extra 专项样本](cross-audit-shots.md)证明齐射能写过 68 格，帧末槽位数量无法证明这个行为正确。需要单独记录申请次数、失败、越界语义和槽位复用顺序。

### 3.2 用新版 EXE 对照一条历史基准

用本地 SHA-256 校验确认两个 EXE 与对应发布 ZIP 内的文件完全一致。固定原版双采样本 `r10-gold/normal6mb`，六面 Normal 魔理沙 B，种子 152380507、6 残机、6 Bomb、128 火力、turbo 1。两边都用 Main `8b53c15` 的 [run_stage.py](run_stage.py#L82-L142)，避免比较器版本不同。

| Windows 构建 | 绘制 | 游戏帧 | 已比逻辑差异 | demo.jsonl SHA-256 前 16 位 |
| --- | --- | ---: | ---: | --- |
| Main 9dd3e96 | 跳过 | 12,435 | 0 | 0fc4ce96f39c40ed |
| Classic 67f6345 | 跳过 | 12,435 | 0 | 0fc4ce96f39c40ed |
| Classic 67f6345 | 执行 | 12,435 | 0 | 0fc4ce96f39c40ed |

三次 Windows 日志的完整摘要相同，均通过原版映射字段比较。没有导出像素，也没有测试 Main 开平滑，零差异仅限这条路线和比较器所选字段。复跑时从项目根目录执行，指定新的空闲输出路径，`$exe` 为待测程序路径。保留绘制时删去最后一个参数。

```powershell
python -B tools/audit/run_stage.py traces/r10-gold/normal6mb traces/new-normal6mb --exe $exe --logic-only --skip-render
```

**验证比较器会不会漏报。** 取 Main 结果的第 5439 帧（从零开始），固定原版行，每次深拷贝 Windows 行并只改一项，再调用 [compare()](compare.py#L193-L223)。原始行无差异。修改只发生在测试内存中。

| 人为变化 | 实际结果 |
| --- | --- |
| score0 加 1 | 报 0 → 1 |
| 第 396 号敌弹的 X 加一个内部坐标单位 | 报 bullet.x，槽 396，3072 → 3073 |
| 删除第 396 号敌弹 | 报 bullet.presence |
| Boss 私有 mode 加 1 | 报 boss_private.mode |
| 再放入同一槽位，或删掉 options_x | 分别拒绝重复布局和缺字段 |
| 单独把 slowdown 或 slow_frames 加 1 | 均未报差异，见上文取样时点。报告应另列未判等项 |

还遇到一个实际的格式问题。旧 `r10-final/6` 的解码日志直接交给当前比较器会报缺少 `options_x`。这属于用例版本不兼容。应先从留存原始记录重新解码并重跑 Windows，无法恢复时明确标记缺证据，不能自动补零或移出比较集。

### 3.3 上游工具的可移植性

在固定版本的独立目录执行 `python -B -m unittest discover -s tests/tools -p "test_harness*.py"`，包括 [harness](https://github.com/Cirno-Labs/opentouhou/blob/aa0d12aa420829af448219938598deb579afa66a/tests/tools/test_harness.py) 和 [recapture](https://github.com/Cirno-Labs/opentouhou/blob/aa0d12aa420829af448219938598deb579afa66a/tests/tools/test_harness_recapture.py)。WSL Arch 30/30 通过。原生 Windows 23/30 通过，4 项依赖缺失的 `os.getuid`，1 项路径行为不同、2 项附件换行符不同。测试包含模拟后端，未据此验证真正的 DOSBox 或 TH04 游戏执行。建议借鉴协议和失败处理，继续用本地已有的 Windows 工具。

本机 MinGW GCC/gcov 16.2.0 使用独立的两文件小程序验证了 `--coverage` 和 `gcov -b -c -j`。同一分支两次运行为不同输入，计数从 [0,1] 累加成 [1,1]。未调用函数显示零次，另一个只编译未链接的文件有 gcno、没有 gcda。只遍历 gcda 会丢失这类文件，而把所有 gcno 都算作未命中也会把未链接文件算进去。第二阶段需核对实际链接清单并分离每条路线的计数。这个小实验没有测出游戏本身的覆盖率。

## 4. 第二阶段建议和验收条件

先做一次可追溯的覆盖率报告，再决定是否投入自动搜索器。

1. **单独构建。** 为 Classic 的 Windows 审计构建启用覆盖率，正式构建保持原样。先跑上表的六面样本，核对插桩前后每帧逻辑和终点，再跑其余可用路线。[CMake 预处理](../../CMakeLists.txt#L21-L44)使用 staged 副本，必须记录 [prepare-source.mjs](../../scripts/prepare-source.mjs) 版本及源码路径映射，抽查行号后才能链接回源码。若用旧构建选项比较，明确标出未链接、优化消除和生成代码。
2. **分开记账。** 每条路线独立收集计数，避免并行进程污染。区分对原版通过的路线、已分歧路线、只有移植版的单测、数据无效。报告列出函数命中数、行覆盖、条件两个方向、未执行函数和命中它的用例。标出编译器生成的异常分支。触发过的代码如果没有相应结果字段，单列为“执行过，结果未核实”。不把第一处分歧之后的执行算作已经对齐。
3. **先补最有价值的三对样本。** 同种输入的 turbo 开关对照，四或五面中弹与临界 Bomb，完整四面到五面与单独五面开局。第三对需先支持连续过关，单关回填只能用作定位。连续路线重点核对 RNG 位置、得分与加残进度、动态难度、机体资源和阶段重置。
4. **固化失败。** 每条用例标明程序和资源摘要、来源版本、输入及初态、时钟模式、读点、比较字段版本、目标事件、预期终点和未判等项。用例不自动更新基准。缺帧、缺目标、缺采集凭据与真实字段不等分开报告。修复后保留同一输入，并跑关联路线，分别列出消除和新增偏差。

第一份报告应能回答“上次改动涉及的分支有哪些原版路线执行过、对应结果如何验证、哪些还没有证据”。不设脱离场景的统一百分比目标，不在公共 CI 上传原版镜像、存档或原始内存。GitHub 可跑合成日志、格式校验和比较器故障注入，原版回归留在有游戏文件的本机。
