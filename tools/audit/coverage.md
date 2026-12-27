# 原版路线与源码覆盖

从 [OpenTouhou 的工作流](opentouhou-workflow.md) 借鉴按目标寻找输入、固定用例、看覆盖缺口再补样本。原版基准仍是指定版本的 TH04 MAIN.EXE。关卡入口由采集器设置，之后只提供按键。请使用自己持有的原版文件。

## 最小复现

在完整仓库根目录使用 PowerShell、MinGW GCC 与同版 gcov、Ninja。按 [README](README.md) 准备 SDL3 和 DOSBox-X 源码。示例用两个独立的新构建目录，普通版和插桩版应来自同一份游戏源码，后者仅用于线下审计。工具压缩包未附带游戏源码。

```powershell
$genso = '../th04-recorder-kit/GENSO'
$hook = (Resolve-Path tools/audit/coverage.cmake).Path.Replace('\','/')
cmake -G Ninja -S . -B build/plain -DCMAKE_BUILD_TYPE=Release
cmake --build build/plain --target th04-port
cmake -G Ninja -S . -B build/cov -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PROJECT_th04_port_INCLUDE=$hook"
cmake --build build/cov --target th04-port
python tools/audit/build_dosbox.py
python tools/audit/boundary_routes.py $genso traces/edges --stage 4 5
python tools/audit/coverage_cases.py build/cov traces/run-edges --boundaries traces/edges --control build/plain/th04-port.exe --genso $genso
python tools/audit/coverage_report.py build/cov traces/run-edges traces/report
Start-Process traces/report/index.html
```

每步成功后再继续。自定义构建若将普通程序放入 bin，调整 `--control`。普通程序所在目录需可写，以存放临时日志。所有结果使用新目录，保留基准及同级 `-repeat` 目录。已有双采可以直接重放。原始内存约每帧 65 KiB，双采、逐帧 JSON 和视频会另占空间。先跑短用例，公开仓库只留工具与合成测试。

## 增加样本

```powershell
python tools/audit/boundary_routes.py $genso traces/weapons --weapons
python tools/audit/coverage_cases.py build/cov traces/run-weapons --weapons traces/weapons --control build/plain/th04-port.exe --genso $genso
python tools/audit/capture_stage.py $genso traces/wait --stage 3 --frames 120 --turbo 0 --timing --logic-only --repeat
python tools/audit/coverage_cases.py build/cov traces/run-wait --case wait traces/wait 3 input_end --control build/plain/th04-port.exe --genso $genso
python tools/audit/coverage_report.py build/cov traces/run-edges traces/report-more --also traces/run-weapons --also traces/run-wait
```

- 临界 Bomb 用原版无输入运行发现首次 Miss，再将 X 放到扣命流程开始的那一帧和晚一帧。两种输入分别要求观察到救回和死亡，后者还要求复活与无敌结束。另跑 Turbo 关闭的晚按路线。用 `--budget` 调整搜索长度。
- 满火力组使用相同初态、种子和 120 帧射击，要求同一角色的 A、B 在自机弹或激光记录上可区分。不开火或只跑低火力时可能观察不到武器差别。
- 120 帧等待示例只验证管线。测试减速要选择弹量足够的区间。可对已有第三面双采的 `stage.bin` 读取 `capture_stage.unpack_plan`，用 `encode` 分别生成仅 turbo 不同的计划，逐个加 `--plan 文件 --timing --logic-only --repeat`。不能在命令行覆盖冻结计划的初态。
- `--case 名称 目录 关卡 出口` 可重复，关卡为 1 至 7，出口取预期事件，如 `next_stage`、`good`、`extra`。`input_end` 只代表耗尽输入。维护机可用 `--r10 traces` 读取保留的 37 条历史路线，目录布局见 [coverage_cases.py](coverage_cases.py)。不同批次命名不能重复。默认两路并行，可用 `--jobs 1` 串行。
- 默认跳过绘制。加 `--draw` 可检查执行绘制后的逻辑，像素仍需走原有视频对照。报告拒绝混合不同绘制模式、构建与普通程序。重新编译前先生成报告。

## 读报告

1. 采集器要求两次独立原版输出逐字节相同。先核输入、出口和双采摘要，再按标量、槽位、Boss 私有字段比较。插桩版和普通版消费同一脚本，要求 Windows 日志逐字节相同。失败看批次下的日志、`result.json` 和用例的 `issues.jsonl`。未通过的用例整条排除，有失败时返回非零。采集阶段就失败的用例没有加入批次，需另保留失败现场。
2. 每个用例独立写 gcda。报告核对链接清单、程序与计数摘要。仅统计 Game、gameLib、portable 及相关项目头文件，按 GCC 的函数、行和控制流边分别计算。带异常出口的一组边单列。覆盖可能来自启动、退出、移植专用代码。没有运行的绘制代码、停用功能和未接入旧函数都可能在分母中。
3. 直接打开离线 `index.html`，选模块、路线和未命中分支，展开关联观测项。追加批次时，展开新增命中表定位首批未覆盖的位置。另有 `coverage.json`、`functions.csv` 和 `files.csv`。HTML 内嵌构建时源码，留在本机。统计按实际消费的按键与开局参数去重，并另列 Windows 日志完全相同的路线。不能用执行覆盖率换算移植准确率。
4. 新增的 `--timing` 在 MAIN+AC4B 读取等待倍数和比较用 AX，在 AAF2、AAFE 观察等待入口和结束，检查等待后倍数已复位。每帧六个小端 uint32 的说明见 [wait_audit.py](wait_audit.py)。原版累计慢帧只在原版侧做自洽检查。Windows 对照的是请求倍数，差异进入 `wait_request` 和 `timing.json`。没有测量 Windows 真实显示时间。旧采集无法补推该值。

## 首批实测

Windows Classic 游戏源码 1b387b4，普通版对应发布程序 67f6345，MinGW GCC 16.2，跳过绘制。37 条存量路线加 13 条定向检查，合计 273,823 帧。按初态和已消费按键为 49 组，按 Windows 日志为 41 组。一面重复测量一次等待，另有 8 对低火力 A、B 日志相同。新增 13 条共 19,039 帧，另用 Main 普通发布程序 9dd3e96 复验，日志与 Classic 相同。

| 目标 | 原版观测，帧从 0 开始 |
| --- | --- |
| 四面 Normal 灵梦 A | 494 中弹，502 仍能救回，503 晚按，534 复活，687 无敌结束 |
| 五面 Normal 灵梦 A | 418 中弹，426 仍能救回，427 晚按，458 复活，611 无敌结束 |
| 一面满火力 | 首帧灵梦 A/B 分别 9、11 发，魔理沙 A/B 分别 7、10 发，A 另有激光 |
| 三面同输入前 1,950 帧 | Turbo 关有 69 帧请求双倍等待，开为 0 |
| 一面 10,669 帧 | 第 10,116 至 10,179 帧连续 64 次双倍等待 |

上述样本已比较的字段均吻合。魔理沙 A 初次双采有一帧的内存偏移 CD97、CD9C 不同，未定位成因，未计入合格样本。另做两次全新采集后通过，仍保留原失败记录。等待比较合计 14,569 帧。另在开启绘制下抽查四面晚按和五面救回两例，共 1,330 帧，逻辑日志一致。

相对 37 条存量路线，新样本多命中 Classic 自机 Chara.cpp 第 156 行的晚按返回，全项目多 9 条普通分支边，其中 6 条来自 OriginalFeatures.cpp 第 30 行的减速判定。Game/Stage 共命中 584/795 个函数、8,574/11,982 行、6,079/10,312 条普通分支边。仍需单独验证连续跨关、完整前端及结局，不能从这些单关结果推断。
