# PC-98 对照工具 · TH04 comparison tools

[English guide](#english) · [TH04 审计与复测记录](audit/README.md) · [逻辑帧格式](README_trace.md)

这些工具用于核对《东方幻想乡》的 PC-98 原版与移植版。先查相同输入下哪一帧、哪个对象的状态开始不同，再看画面上的影响。移植其他旧作时，可以只取录像解码、比较或报告部分。

## 不用原版文件，先试两个例子

在 [Actions](https://github.com/the-hereafter/th04-port/actions/workflows/build.yml) 选一次运行，下载 `th04-tools-*.zip`。也可以直接用仓库源码。以下命令在含有 `tools/` 的目录执行。全套测试使用 Windows x64、Python 3.12、NumPy 和 Pillow，录制器会在导入时调用 Win32 接口。

```powershell
python -m pip install -r tools/requirements.txt
python -B -m unittest discover -s tools -p test_audit.py -k test_slot_and_coordinate -v
python -B -m unittest discover -s tools -p test_diff_visual.py -k test_local_sprite_shift -v
python -B -m unittest discover -s tools
```

- [逻辑例子](test_audit.py) 将第 234 号槽位中敌弹的 X 坐标从 5376 改成 5377。比较器应返回 `('bullet.x', 234, 5376, 5377)`。把该弹删掉，报告会变成 `bullet.presence`。测试通过表示找到了预设差异。
- [画面例子](test_diff_visual.py) 用合成帧模拟精灵偏移。另有漏帧、录像时钟漂移和仅 HUD 变化的用例，可用来检查新游戏的判断规则。

## 移植到另一部旧作

| 任务 | 从哪里看 | 换游戏时要做什么 |
| --- | --- | --- |
| 读取录像 | [zmbv_reader.py](zmbv_reader.py)、[录像说明](README_recorder.md) | 保留兼容的 ZMBV 或 T4FR 解码。核对分辨率、像素格式和时间戳。 |
| 对齐画面 | [diff_visual.py](diff_visual.py)、[双窗对照](README_side_by_side.md) | 重设游戏区、HUD 和动画遮罩。先排除整帧早晚，再查局部绘制。 |
| 采集原版状态 | [build_dosbox.py](audit/build_dosbox.py)、[捕获钩子](audit/th04_capture.inc)、[关卡钩子](audit/th04_stage.inc) | 在目标版本确认输入读取和逻辑帧边界。重新确定指令位置、段地址、内存布局和初始化条件。 |
| 对齐对象 | [compare.py](audit/compare.py) 的 `FIELDS`、`POOLS`、`decode`、`compare` | 两端统一坐标单位、符号、对象槽位和有效标记。先对齐输入、自机和 RNG，再增加敌弹、道具和 Boss。 |
| 稳定复现 | [capture_stage.py](audit/capture_stage.py)、[route_matrix.py](audit/route_matrix.py)、[run_stage.py](audit/run_stage.py) | 换掉 TH04 的开局状态、随机种子和按键路线。同一输入先在原版跑两次，确认结果稳定。 |
| 看差异 | [build_viewer.py](audit/build_viewer.py)、[阶段报告](audit/stage_report.py)、[测量修复效果](audit/measure_fix.py) | 适配字段名、画面区域和报告链接，分别统计消除和新增的差异。 |

建议从固定场景的几百帧起步。输入序列相同仍可能采在更新前后两个不同的时刻。先核对暂停、对话和换页附近的帧号，避免把一次错位算成几千个逻辑错误。TH04 的内存地址、对象数量、按键脚本和文字层时序都需要按目标版本重新验证。

## 在 TH04 上做完整对照

见[原版采集和路线说明](audit/README.md)及[运行时回归](README_trace.md#runtime-regression-checks)。使用自己的原版数据，在独立工作目录生成采集和存档。工具源码包不含原版数据、个人录像、基准采集或编译好的 DOSBox-X。编译 `th04-round2` 需要完整的项目源码。部分历史记录指向当时本地的 `traces/`。

## English

These tools compare a PC-98 game with its port. Download the tools ZIP from a [workflow run](https://github.com/the-hereafter/th04-port/actions/workflows/build.yml) or clone the repository. Run the commands above from the directory containing `tools/` on Windows with Python 3.12. The offline tests use synthetic inputs. The first deliberately moves bullet slot 234 by one coordinate unit. The second checks whether a sprite shift is reported as a local event.

For another game, start with [video decoding](zmbv_reader.py) and [synthetic frames](test_diff_visual.py). Adjust the playfield and HUD bounds. For logic comparisons, find the game's own input and tick boundaries, replace the TH04 hooks and update the [memory decoder and object tables](audit/compare.py). Record the same input twice on the original. Compare player coordinates and RNG state before adding object pools. Check the first divergent tick before interpreting later pixel differences.

Bring your own retail files for real captures. The tools archive contains source and tests. Building the native probe requires the full repository. See [LICENSE](../LICENSE) and [third-party notices](../THIRD_PARTY_NOTICES.txt).
