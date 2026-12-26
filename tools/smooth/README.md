# 平滑显示采集工具

这是 Windows 离线诊断工具。用游戏自己的绘制路径采集，保留实际绘制顺序。它不模拟显示器的响应。正式构建不启用 TH04_MOTION_AUDIT，Web 不编入采集模块。后续任务见 [接力清单](ROADMAP.md)。

## 局部平滑实验 · smooth/targeted

从 `smooth/off-locked` 的 `3c2f240` 分出，沿用 main `cfcd0d1` 的时钟。实验只针对开启平滑的绘制阶段，不切换计时方案。回归采用四段 DEMO、四面和五面录像开头以及 Extra 录像开头。

| 改动 | 对照依据 |
| --- | --- |
| `ecffb79` 米弹用原 8×8 实心掩码和单独阴影。放大显示时敌弹位置对齐到输出像素。 | 四面 DEMO1 第 3835–3900 帧，相位 128 共 10,970 次米弹提交。固定中心只切换轮廓，改变 525,829 个像素，目标外为 0。 |
| `b0bee05` 灵梦符 28/29 的位置和图案都按逻辑帧更新。其他射击和命中特效保留原路径。 | 四面 replay00 第 800–850 帧，分别检查相位 0、128、256。每组 885 次符绘制均落在原版整数坐标，目标外无差异。 |
| `f5e7a35` 四面阴阳玉按原图顺时针旋转，位置和角度共用相位，每两个逻辑帧前进 90°。每颗只提交一个四边形。 | 练习跳段 3、5 各 657 帧，分别记录 2,851 和 2,580 次绘制。相位 128 的变化都在目标范围内。窗口样本中筛出的 124 个独立关键姿态均与原图逐像素重合。 |

三次改动后各自重跑关平滑的 18,852 帧，画面逐帧一致。Extra 旧基线多一次 `slow_frames`，保留原始记录，归一化该项后其余逻辑日志一致。不能用这一结果推断实机耗时、原版对齐程度或人眼观感。

### 试玩回归 · 粉弹白线与六面开枪抖动

- 以 `fb0a8ae` 为对照，视口 1504×940 时，16×16 图案 60 顶边正好落在像素中心，最近邻采样越界读到同图集的相邻贴图。固定 16 行位置，以独立贴图为对照，在 15 种视口下检查弹顶的多余白像素。8 种有异常，合计 117 个。平滑图集增加一圈边缘复制后为 0。只统计弹顶白线，内部等距取样点仍可能因浮点舍入选中不同像素。
- 六面练习 `--practice --stage 5 --warp 2 --section 0 --key 0-489:90`，四种机体分别采集窗口第 5632–5674 帧的 0、64、128、192 相位。旧版幽香受击时两半图案复用同一纹理，第二次上传导致本帧无法重绘。四相位完全相同的帧依次为 5、8、12、7。平滑下本体和分身的左右两半分别使用独立纹理后全部为 0。无射击的灵梦 A 对照前后均为 0。
- `th04-round2` 检查图集四边及角点，并验证四张受击图案在后续显示相位仍能各自重绘。关闭平滑仍用紧密图集与单张受击纹理。

### 修改渲染路径时的回归检查

- `ecffb79` 把敌弹移到输出视口后，原先紧密排列的图集在非整数缩放时暴露了边界采样问题。最近邻只决定选哪个像素，纹理边缘限制也只保护整个图集。改图集、UV、裁剪或像素对齐时，除整数倍外，至少测 1504×940 和一个奇数宽度视口。移动精灵跨过半像素位置，拿独立贴图核对四边和四角。
- 六面抖动是受击闪白与平滑重绘的交互。绘制列表保存纹理编号，命令提交后继续改写同一纹理会让这一帧失去重绘条件。新加动态纹理时检查同帧内每个仍可见的版本能否保留到最后一次重绘。用持续射击和停火各跑一次，比较运动中的多个插值相位，并覆盖分身同时受击。
- 发布前运行带原版资源的 `th04-round2`。不要只看逻辑帧截图。另取实际输出视口的图像，确认平滑关闭的基线、平滑开启的边界和连续重绘都符合预期。

### 输出像素定位

原生帧缓冲仍是 640×480，上下各裁 40 行。平滑开启且进入可插值场景时，先画背景和下层，再把敌弹及其上层已有的绘制批次按原顺序直接提交到输出视口。只有敌弹按输出网格取整。Windows 使用窗口实际视口，Web 使用 1280×800 画布，CSS 比例不变。无需将背景、特效和贴图全部重制为两倍分辨率。需要读取原生帧缓冲的调色板、震屏等效果会退回原生合成。640×400 录制文件只能核对原生合成，不能证明放大精度。

### 复核窗口输出

仅限 `TH04_MOTION_AUDIT` 诊断构建。每次在新的临时存档目录下启动，使用绝对路径指定游戏和资源。设置 `TH04_AUDIT_MODE=pixel-grid`、`TH04_AUDIT_PHASE=0`、`TH04_AUDIT_SCREEN=3861-3881`，使用 `--mute --render-all --demo 1 --demo-rec <DEMO1.REC> --smoke-frames 4120`。不要同时指定 `--dump-frames`。每个逻辑帧写四份 `display-帧号-相位.rgb`，相位为 0、64、128、192，1280×800 RGB8，第一行为底行。每个逻辑帧合计约 11.7 MiB。此模式固定相位，不用来测帧率。

六面录像第 2915 帧，相位 128 时，按两倍输出网格估算，槽位 1800 的绘制中心到自身上一帧约 5.70 个游戏像素，到邻弹 1951 上一帧约 1.58 个游戏像素。两颗弹使用同系列的不同方向图案 87 和 86。位置错配条件仍在，不能把这个距离换算成重影率。保留原有弹速和弹距，后续按同一显示器、刷新率和播放速度评估。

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

三组均保留原有平滑适用条件。采集器只在绘制时临时开启选项。场景自身禁止平滑时不强行插值。脚本默认跑三组，单独采样可用 `--modes round`。compare_pellets.py 需要三组齐全，分别比较前两列和后两列。检查数量、身份、图案、逻辑位置、非目标物体提交中心及目标区域外像素。启用全屏震动或后处理时，提交中心与最终图像可能有偏移，应单独检查。报告像素数是模式差异总量，不是错误像素或重影率。

## 数据契约

- manifest.json 包含输入和程序的 SHA-256、采集参数和逐行逻辑摘要。不同模式、相位的逻辑日志除 slow_frames 外必须一致。slow_frames.csv 每行保存原始的关卡、帧号和累计超时数。
- motion.csv 每行对应一个已提交绘制的对象。pool 为 pellet、enemy、shot 或 orb。只记录普通米弹、16×16 敌弹主体、自机弹和四面阴阳玉。米弹双层画法仅记一次。云雾和清弹特效不作为普通米弹计数。
- 使用 (stage, pool, slot, generation) 追踪对象。generation 在 Forget 清理旧样本时更新，不暴露内存地址。相同调用顺序的独立采集才可直接按生成号配对。图案 pattern 为当前贴图索引，普通米弹固定为 -1。
- x、y 是游戏区中的当前坐标，单位为游戏像素。draw_x、draw_y 由提交位置、相位和插值偏移按渲染公式算出，原点是 640×400 帧左上角，常规游戏区左上为 (32,16)。它们不代表最终像素的亮度中心或面板扫描位置。
- frames.t4fr 为无损 RGB，沿用 tools/zmbv_reader.py。review.py 输出纯本地 HTML，左右键逐帧，点击同步放大。不要用翻页速度评估帧间隔。

## 动画与身份对照

只使用上面的诊断构建。--orb-section 会从四面魔理沙自机的 Boss 练习进入，关卡计数从中途开始，--ticks 与逻辑帧号不等价。以下命令假定已设置 $exe、$assets、$replay 三个变量，分别指向诊断程序、独立资料目录和本机六关录像。

```powershell
python -B tools/smooth/capture.py --exe $exe --assets $assets --orb-section 3 --ticks 700 --first 12850 --last 13506 --modes round orb-fixed --out build/sample-orb3
python -B tools/smooth/capture.py --exe $exe --assets $assets --orb-section 5 --ticks 700 --first 12850 --last 13506 --modes round orb-fixed --out build/sample-orb5
python -B tools/smooth/capture.py --exe $exe --assets $assets --replay $replay --stage 4 --ticks 1100 --first 800 --last 850 --modes round shot28 shot29 --out build/sample-shot
python -B tools/smooth/capture.py --exe $exe --assets $assets --replay $replay --stage 6 --ticks 3250 --first 2880 --last 2970 --modes round neutral identity single --target enemy 1800 6416 --out build/sample-fast
python -B tools/smooth/capture.py --exe $exe --assets $assets --demo 1 --ticks 4150 --first 3835 --last 3900 --modes round neutral identity single --target pellet 121 9279 --out build/sample-dense
python -B tools/smooth/check_variants.py build/sample-fast
```

对每个输出目录分别运行 check_variants.py。它会核对目标数量、绘制顺序、槽位和生成号、位置和目标区域外的像素。固定图案不改变自机符以外的射击类型，阴阳玉分别保留原本的两组颜色。identity 和 neutral 使用相同的近似 Rec.601 亮度和原透明度，目标显示为红色，同族其他对象为青色或黄色。single 仅隐藏同族内其余对象，仍执行其更新和运动追踪。enemy 只包含图案 76–91，pellet 只包含普通米弹。

槽位和生成号仅对同一输入及起播条件有效。更换录像或代码后，先以 round 采一组，运行 `python -B tools/smooth/analyze_columns.py <motion.csv> --summary --out <report.json>`，从 top_windows 的 peak_pair 选择目标。窗口平均速度、间距与峰值弹对的速度、间距要分开看。R 是匀速假设下的近似量。静态截图不能证明视觉混叠的实际强度。

`python -B tools/smooth/analyze_sprites.py <本机原版主档案> --summary` 可检查掩码、亮度中心与旋转关系。lum_step_px 是相邻图案的亮度中心位移，max_pair_dist_px 是任意两张图案之间的最大距离。两者都不表示碰撞位置发生移动。

本地只读脚本测试用 `python -B -m unittest discover -s tools/smooth`。普通构建不得启用 TH04_MOTION_AUDIT。
