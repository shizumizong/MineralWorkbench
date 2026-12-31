# 测试报告

测试环境：Windows（本机 CPU 推理、CUDA GPU 训练）、Qt 6.8.2（MinGW 64-bit）、Python 3.11（工程内 `.venv`，复用 Anaconda 依赖）、MySQL 8.0.46（本机 3306 实例，库 `mineral_workbench`，Qt QMYSQL 驱动）、PyTorch + Ultralytics（YOLO26n-cls）、ONNX Runtime（CPUExecutionProvider）。
测试数据：`docs/test_data/benchmark.json`、`docs/test_data/train_summary.json`、`docs/figures/ui/selftest.json`、`models/quant_report.json`、`runs/mineral_yolo26n_cls-5/results.csv`、`datasets/split_manifest.csv`。

## 一、功能测试（自动化冒烟 `--selftest`）

```bat
qtapp\release\MineralWorkbench.exe --selftest --shot docs\figures\ui
```

程序自动完成：错误密码被拒绝 → admin 登录 → researcher 登录并校验其菜单 → 连接 MySQL（库/表不存在时自动创建 `mineral_workbench` 并执行 `schema.sql`、`seed.sql`）→ 打开主窗口与 6 个页签 → 自动拉起推理服务并等待就绪 → 打开样本图触发 PyTorch / ONNX FP32 / INT8 推理并写入 MySQL → 逐页截图并写出 `selftest.json`。

最近一次运行结果（退出码 0，干净库首次运行）：

| 检查项 | 结果 |
|---|---|
| `pass` | **true** |
| `database` | `mysql://127.0.0.1:3306/mineral_workbench` |
| `service_ready`（服务就绪且推理写入数据库） | true |
| `login_wrong_password_rejected`（错误密码被拒绝） | true |
| `researcher_login_ok` | true |
| `researcher_menus` | label / infer / int8infer / records（无 train、quant） |
| `admin_menus` | label / train / quant / infer / int8infer / records |
| `tab_count`（管理员可见页签数） | 6 |
| `infer_records_after`（推理记录） | 4（干净库首次运行），再次运行累加 |
| `recent_infer` 示例 | int8: chrysocolla 99.22% 11.1 ms；onnx: chrysocolla 99.52% 10.7 ms；pt: chrysocolla 99.52% 约 1.3 s（首次加载） |
| `label_count`（标注记录） | 14 |
| `log_count`（操作日志） | 7 |

对应截图：`docs/figures/ui/ui_00_login.png`（登录）、`ui_01_label.png`（标注）、`ui_02_train.png`（训练）、`ui_03_infer.png`（实时推理）、`ui_04_quant.png`（量化）、`ui_05_int8infer.png`（量化推理）、`ui_06_records.png` 与 `records_1_logs.png`…`records_5_infer.png`（数据中心）。

## 二、数据库测试（MySQL 8.0）

- `mysql -h127.0.0.1 -uroot -p123456 < sql/schema.sql` 与 `sql/seed.sql` 均一次执行成功，创建 `mineral_workbench` 库、9 张表与基础数据（2 角色、2 账号、6 菜单、10 条角色菜单授权、14 条标注、1 条训练、1 条量化、6 条操作日志）。
- 表引擎 InnoDB、字符集 utf8mb4，字段带中文注释；`sql/seed.sql` 由 `scripts/gen_seed.py` 读取真实训练/量化结果生成。
- Qt 端使用自编译的 `qsqlmysql.dll`（Qt 6.8 源码 `qsql_mysql.cpp` + MySQL 8.0.46 客户端库，MinGW 13.1 构建），随程序部署 `libmysql.dll`、`libssl-3-x64.dll`、`libcrypto-3-x64.dll`。
- 删除库后启动程序可自动重建并写入基础数据；`--selftest` 下三后端推理各写入 1 条 `infer_record`，并写 `operation_log`，实测通过。

## 三、跨语言协议手工测试

```bash
printf '{"cmd":"info","id":1}\n{"cmd":"predict","backend":"int8","image":".../L001.jpg","top":3,"id":2}\n{"cmd":"quit"}\n' \
  | .venv/Scripts/python.exe scripts/qt_service.py --root .
```

实测输出（节选）：

```
@@{"t":"ready","classes":["biotite","bornite","chrysocolla","malachite","muscovite","pyrite","quartz"],"imgsz":224,"onnx":true,"int8":true}
@@{"t":"info",...,"id":1}
@@{"t":"result","backend":"int8","file":"L001.jpg","ms":11.1,"top":[{"name":"chrysocolla","prob":0.992157},{"name":"malachite","prob":0.003922},{"name":"quartz","prob":0.0}],"id":2}
```

服务启动到就绪约 1 秒内（依赖已预热时），单张 INT8 推理 10–20 ms。

## 四、模型精度与推理性能（1130 张验证集）

测试脚本：`scripts/benchmark.py`（逐张推理、统计耗时与 Top-1，imgsz 224，CPU，自动选取 `runs/` 下最新一次完整训练的 `best.pt`）。

| 推理后端 | 模型体积 | 准确率 | 正确 / 总数 | 平均耗时 | P50 | P95 |
|---|---|---|---|---|---|---|
| PyTorch `best.pt`（mineral_yolo26n_cls-5） | 3.21 MB | 88.76% | 1003 / 1130 | 35.10 ms | 28.82 ms | 68.68 ms |
| ONNX Runtime FP32 | 6.18 MB | 88.85% | 1004 / 1130 | 4.39 ms | 4.08 ms | 5.39 ms |
| ONNX Runtime INT8 | 1.80 MB | 88.94% | 1005 / 1130 | 3.75 ms | 3.47 ms | 4.56 ms |

分类别准确率（同一验证集，各类张数：黑云母 214、斑铜矿 84、硅孔雀石 108、孔雀石 200、白云母 69、黄铁矿 218、石英 237）：

| 类别 | PyTorch | ONNX FP32 | ONNX INT8 |
|---|---|---|---|
| 黑云母 biotite | 96.26% | 96.73% | 96.73% |
| 斑铜矿 bornite | 65.48% | 65.48% | 65.48% |
| 硅孔雀石 chrysocolla | 85.19% | 85.19% | 85.19% |
| 孔雀石 malachite | 93.50% | 94.50% | 93.50% |
| 白云母 muscovite | 43.48% | 42.03% | 44.93% |
| 黄铁矿 pyrite | 98.62% | 98.17% | 98.62% |
| 石英 quartz | 91.98% | 91.98% | 91.98% |

结论：ONNX Runtime 相比 PyTorch 平均提速约 8.0 倍（INT8 约 9.4 倍），P95 抖动由 68.68 ms 降至 5.39 ms / 4.56 ms；INT8 量化后体积压缩 70.9%，平均耗时再降至 3.75 ms，验证集准确率 88.94% 与 FP32（88.85%）基本持平并略高于 PyTorch（88.76%），未出现精度损失；误差集中在白云母、斑铜矿两类。

## 五、数据集划分

原始数据 5640 张（7 类，各类 344～1185 张不等），由 `scripts/split_dataset.py --seed 42` 按类别分层 8:2 随机划分为「训练集」与「验证集」两个文件夹（`datasets/训练集`、`datasets/验证集`），结果：

| 类别 | 训练集 | 验证集 | 合计 |
|---|---|---|---|
| 黑云母 biotite | 856 | 214 | 1070 |
| 斑铜矿 bornite | 334 | 84 | 418 |
| 硅孔雀石 chrysocolla | 431 | 108 | 539 |
| 孔雀石 malachite | 798 | 200 | 998 |
| 白云母 muscovite | 275 | 69 | 344 |
| 黄铁矿 pyrite | 868 | 218 | 1086 |
| 石英 quartz | 948 | 237 | 1185 |
| **合计** | **4510** | **1130** | **5640** |

清单见 `datasets/split_manifest.csv`。ultralytics 分类训练要求 `train`/`val` 两个子目录名，`qt_train.py` / `train.py` 在 `datasets/.yolo_cls/` 下创建指向 `训练集` / `验证集` 的目录联接作为训练数据根。

## 六、训练与量化过程记录

- 训练（`runs/mineral_yolo26n_cls-5`，2026-12-31 15:03:30–16:01:00）：YOLO26n-cls，`epochs=100`、`batch=32`、`imgsz=224`、`device=0`、`workers=4`、`optimizer=auto`、`lr0=0.01`；训练损失 1.7953 → 0.4669，验证损失 1.6114 → 0.4119；验证 Top-1 由 37.43% 提升到最佳 **88.76%**（epoch 100），Top-5 99.56%；用时 57 分 19 秒（`results.csv` 累计 3439.39 s，日志 `logs/train_r3.log`），过程见 `docs/figures/fig_train.png`。
- 量化（`models/quant_report.json`，2026-12-31 16:01，`scripts/qt_quantize.py`）：`best.pt` → ONNX FP32（opset 13，6.18 MB）→ 静态 INT8（QDQ、per-channel、校准 100 张）1.80 MB；在 100 张抽检样本上 FP32/INT8 准确率均为 84.00%，平均耗时 21.8 ms → 18.9 ms（该耗时含图片读取与预处理，与上节基准脚本口径不同，趋势一致）。

## 七、已知问题与改进方向

1. 白云母准确率偏低（42.0%–44.9%）、斑铜矿 65.5%：两者与相近类别（黑云母、黄铁矿等）外观混淆，后续可加入更多样本、数据增强与更强骨干。
2. 桌面端只做了整图分类，未做目标检测 / 实例分割；标注也只支持整图打类别标签。
3. 基准测试为单进程逐张，未测批量推理吞吐；GPU 环境下的时延未纳入本次统计。
4. 量化脚本内置抽检（100 张）与基准脚本（1130 张）计时口径不同，报告中已分别注明。
5. 训练末尾 Ultralytics 关闭 dataloader 时偶发 `pin_memory` 共享事件告警（退出码非 0），但 100 轮结果与 `best.pt` 已完整保存（`100 epochs completed`），不影响后续量化与评测。

## 八、复现命令

```bat
:: 0) 确认 MySQL 运行（3306）
scripts\start_mysql.bat

:: 1) 重新划分数据集（按类别分层 8:2：训练集 / 验证集，固定种子 42）
.venv\Scripts\python.exe scripts\split_dataset.py

:: 2) 功能自测 + 截图（自动建库建表并写入基础数据）
qtapp\release\MineralWorkbench.exe --selftest --shot docs\figures\ui

:: 3) 三后端基准（1130 张验证集）
.venv\Scripts\python.exe scripts\benchmark.py

:: 4) 协议联调
.venv\Scripts\python.exe scripts\qt_service.py --root .

```
