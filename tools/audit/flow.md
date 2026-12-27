# 连续跨关与结局对照

在仓库根目录运行。使用 Python 3.10 以上版本，先按 [构建说明](README.md) 准备 MinGW、Ninja、SDL3、DOSBox-X 和自己持有的 TH04 原版目录。整局两次采集加上 Windows 记录建议预留 15 GiB 以上。每次运行使用新的输出目录。

## 构建专用程序

```powershell
$genso = '../th04-recorder-kit/GENSO'
$hook = (Resolve-Path tools/audit/flow.cmake).Path.Replace('\','/')
cmake -G Ninja -S . -B build/flow -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PROJECT_th04_port_INCLUDE=$hook"
cmake --build build/flow --target th04-port
python tools/audit/build_dosbox.py
```

flow.cmake 只在独立构建目录的 staged 副本内插入按键和场景记录。该程序用于离线对照，不能作为试玩包发布。原版文件在临时副本中运行。请保留 GAME.BAT、原版程序、游戏资源和 MIKO.CFG。用相同的 GENSOU.SCR，避免榜单初始化改变随机数。原版程序版本由 capture_flow.py 校验。

## 整局复采

```powershell
python tools/audit/capture_flow.py $genso traces/full --rank 3 --lives 3 --ending good --repeat
python tools/audit/flow_run.py traces/full traces/full-win --exe build/flow/th04-port.exe --genso $genso
```

第一遍通过 OP 标题和选人，固定灵梦 A、种子 10、两个 Bomb、Turbo 开。自动输入根据原版当前状态选键，之后保存各关实际消费的按键。第二遍从 OP 重新启动，禁用自动决策，只回放已冻结的输入。结果取决于初始配置与资源，未到达指定结局会报错。也可调用 capture_flow.capture，以同一组已冻结输入独立采集两次，目录分别命名为 full 和 full-repeat。

Windows 端通过标题和选人进入正常游戏，逐帧送入按键，转关不恢复原版快照。对话略过等待，续关按确定键。检查各关入口和每次更新结束时的已映射字段，包括随机数环、角色、射击、计分和对象槽位。最后一次 GameExecl 在更新中途退出，单独核对输入、位置、分数、总帧数等字段。对照 OP、MAIN、MAINE 的场景顺序、转关、续关决定、结局种类和统计交接。Windows 独有的保存录像提示单列。菜单、对话、Staff Roll 只查关键节点，未验证每个显示帧、音频和真实机器的慢帧比例。

## 从指定关开始

```powershell
python tools/audit/capture_flow.py $genso traces/cross --plan stage4.bin --next input5.bin --ending prefix --repeat
python tools/audit/flow_run.py traces/cross traces/cross-win --exe build/flow/th04-port.exe --genso $genso
```

stage4.bin 使用 capture_stage.encode 的非视频格式。input5.bin 是每帧一个小端 uint16 的按键流，可以给 --next 依次传多个文件。此模式仅在首关设置入口参数，原版和 Windows 都跳过实际选人。--ending 可取 prefix（最后一关耗尽输入）、score（续关用尽进入登记）、bad 或 good。仅支持正篇连续关卡。Extra 使用单关工具。

## 读取结果

- 原版 flow.json 保存程序和数据校验值，events.bin 记录进程切换和驻留区，events.json 供阅读。oracleN.bin 保存每帧的 DS 与驻留区，keysN.bin 保存实际按键。复采校验独立读取原始文件。
- Windows 的 scenes.txt 列顺序见 flow_run.SCENE_FIELDS，15 代表进入 Staff Roll。logic.json 按关保留全部差异计数、首个不同值、上一关残留值及首次赋值。verified.json 保存复采和结果校验值。进程退出码 0 表示通过当前判定条件。
- 默认要求两次原版输出字节一致，并对所有映射差异返回非零。若复采仅在栈指针下方有变化，两个命令均可显式加 --allow-dead-stack。仅接受已记录 SS 和 SP 符合约定、变化局限于 SP 下方 48 字节且解码结果相同的情况，逐字节列入 dead_stack。此时不能称为原始快照完全相同。
- flow_run.py 可显式加 --allow-inactive。仅当原版沿用上一关同地址旧值、移植版为零，且到已核定的 Boss 阶段第一次赋值时两边对齐，才把此前的差异列入 prior_storage。原始计数始终保留，后续偏差仍会失败。结果只适用于走到的路线与已映射字段。

## 根据覆盖缺口搜按键

按 [覆盖说明](coverage.md) 准备普通版、覆盖版和已有的 coverage.json。以下命令先取得一面输入，再从已有的未命中位置中选择目标。若只查 Extra，可以省略第一条命令，加 --target pool。

```powershell
python tools/audit/route_matrix.py traces/seeds traces/seeds-win --routes normal1rb --capture --exe build/plain/th04-port.exe --genso $genso
python tools/audit/search_routes.py traces/report/coverage.json traces/search --exe build/flow/th04-port.exe --stage1 traces/seeds/normal1rb/stage.bin --genso $genso --confirm
python tools/audit/coverage_cases.py build/cov traces/gain --case orange traces/search/orange/retail 1 input_end --case pool traces/search/pool/retail 7 input_end --control build/plain/th04-port.exe --genso $genso
python tools/audit/coverage_report.py build/cov traces/run-edges traces/combined --also traces/gain
```

仅为实际找到的目标传 --case。支持的一面目标包括奥莲姬第二阶段的轮次上限和第四阶段的超时转移。Extra 检查灵梦 B 在 68 个常规槽位用完后写入的额外槽位，在 Boss 复用相同内存前停止。两者都先在 Windows 试选输入，再通过 --confirm 在原版独立复采两遍，最后由覆盖工具核验相同事件。--budget 限制每个目标的候选数。合并多批同构建的结果时，可用 --baseline-cases N 将前 N 条已验证路线设为比较基准。
