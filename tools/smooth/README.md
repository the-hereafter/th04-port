# 平滑显示采集工具

这是 Windows 离线诊断工具。用游戏自己的绘制路径采集，保留实际绘制顺序。它不模拟显示器的响应。正式构建不启用 TH04_MOTION_AUDIT，Web 不编入采集模块。后续任务见 [接力清单](ROADMAP.md)。

## 复现

需要仓库原有 Windows 构建环境，Python 3.10 以上和 NumPy。导出本地对照页另需 Pillow。构建时可按仓库说明指定 TH04_SDL3_ROOT。准备独立 assets 目录，含本地游戏的两份原版资料文件与所选 DEMO 的 REC。使用 RPY 时无需 REC。

```powershell
cmake -S . -B build/lab -G Ninja -DCMAKE_BUILD_TYPE=Release -DTH04_MOTION_AUDIT=ON
cmake --build build/lab --target th04-port --parallel 6
python -B tools/smooth/capture.py --exe build/lab/th04-port.exe --assets build/ab/assets --demo 1 --ticks 4200 --first 3790 --last 3995 --out build/lab/sample
python -B tools/smooth/compare_pellets.py build/lab/sample
python -B tools/smooth/review.py build/lab/sample --first 3830 --count 32
```

采集器使用新的输出目录，每次运行一个模式和相位，临时目录内有独立的配置和完整 T4FR。只长留选择的帧段、对象表、超时统计和清单。完整回放可能需要较大的临时空间。原版资料、个人录像及包含游戏画面的导出文件仅留在本机。

把 `--demo 1` 换成 `--replay <path> --stage 4` 可从四面起播。关卡参数为 1–7，CSV 中 stage 沿用引擎的 0–6。一次只采一关，--ticks 含开场和转场，--first 和 --last 是含两端的关内逻辑帧。不要跨过换关点。支持 `--phases 0 64 128 192 256`，分别表示前一采样点至当前采样点的 0%、25%、50%、75%、100%。短序列每帧只采一个固定相位。观察同一逻辑帧的插值时，需比较多次不同相位的采集结果。

## 三组条件

| 模式 | 米弹的位置 | 米弹画法 |
| --- | --- | --- |
| round | 保留小数 | 当前圆形软边与阴影 |
| round-grid | 固定相位插值后取整 | 同一圆形软边与阴影 |
| pixel-grid | 与 round-grid 相同 | 原像素贴图及独立阴影 |

三组均保留原有平滑适用条件。采集器只在绘制时临时开启选项。场景自身禁止平滑时不强行插值。脚本默认跑三组，单独采样可用 `--modes round`。比较程序需要三组齐全，分别比较前两列和后两列。检查数量、身份、图案、逻辑位置、非目标物体提交中心及目标区域外像素。启用全屏震动或后处理时，提交中心与最终图像可能有偏移，应单独检查。报告像素数是模式差异总量，不是错误像素或重影率。

## 数据契约

- manifest.json 包含输入和程序的 SHA-256、采集参数和逐行逻辑摘要。不同模式、相位的逻辑日志除 slow_frames 外必须一致。slow_frames.csv 每行保存原始的关卡、帧号和累计超时数。
- motion.csv 每行对应一个已提交绘制的对象。pool 为 pellet、enemy、shot 或 orb。只记录普通米弹、16×16 敌弹主体、自机弹和四面阴阳玉。米弹双层画法仅记一次。云雾和清弹特效不作为普通米弹计数。
- 使用 (stage, pool, slot, generation) 追踪对象。generation 在 Forget 清理旧样本时更新，不暴露内存地址。相同调用顺序的独立采集才可直接按生成号配对。图案 pattern 为当前贴图索引，普通米弹固定为 -1。
- x、y 是游戏区中的当前坐标，单位为游戏像素。draw_x、draw_y 由提交位置、相位和插值偏移按渲染公式算出，原点是 640×400 帧左上角，常规游戏区左上为 (32,16)。它们不代表最终像素的亮度中心或面板扫描位置。
- frames.t4fr 为无损 RGB，沿用 tools/zmbv_reader.py。review.py 输出纯本地 HTML，左右键逐帧，点击同步放大。不要用翻页速度评估帧间隔。
