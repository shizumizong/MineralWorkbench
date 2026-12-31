# 矿物识别工作台（MineralWorkbench）

《工程案例》课程 **项目2：集成深度学习算法的桌面应用系统**。  
Qt 6（C++17）桌面端 + Python 算法服务一体化：面向 7 类矿物图像（黑云母、斑铜矿、硅孔雀石、孔雀石、白云母、黄铁矿、石英）的**图像标注、模型训练、模型量化、图像分析（推理）** 全流程工作台，配套 MySQL 8.0 数据库（库名 mineral_workbench，9 张表，RBAC + 操作日志）。

## 一、技术栈

| 层次 | 选型 | 版本 / 说明 |
|---|---|---|
| 桌面端 | Qt Widgets + C++17 + qmake | Qt 6.8.2（MinGW 64-bit），windeployqt 部署 |
| 跨语言调用 | QProcess 子进程 + 按行 JSON | 协议消息以 `@@` 前缀，与库日志分离 |
| 算法 | Python 3.11 + PyTorch + Ultralytics (YOLO26n-cls) | 训练、ONNX 导出（opset 13） |
| 推理 / 量化 | ONNX Runtime | FP32 与静态 INT8（QDQ、per-channel） |
| 数据库 | MySQL 8.0.46（Qt QMYSQL 驱动，自编译 `qsqlmysql` 插件） | 库 `mineral_workbench`，9 张表，InnoDB / utf8mb4，满足 3NF |
| 绘图 | matplotlib | 架构图、用例图、时序图、训练曲线、性能对比图与陈氏 E-R 图（`docs/figures/*.png`） |

## 二、目录结构

```
MineralWorkbench/
├── qtapp/                    Qt C++ 工程（qmake）
│   ├── MineralWorkbench.pro
│   ├── main.cpp / mainwindow.*        入口、主窗口（菜单/工具栏/状态栏/页签）
│   ├── logindialog.*                  登录对话框
│   ├── labelpage.*                    图像标注
│   ├── trainpage.*                    训练监控
│   ├── quantpage.*                    模型量化
│   ├── inferpage.*                    实时推理 / 量化推理
│   ├── recordspage.*                  数据中心（5 类记录）
│   ├── database.*                     MySQL 访问层（QMYSQL，自动建库建表）
│   ├── mysqlplugin/                   Qt MySQL 驱动插件源码（qsqlmysql）
│   ├── pyworker.* / servicehub.*      QProcess 与事件总线
│   ├── theme.h / logview.* / metricchart.* / resultbars.* / apppaths.h
│   └── release/                       构建 + windeployqt 产物（MineralWorkbench.exe，不纳入仓库）
├── scripts/                  Python 算法与工具脚本
│   ├── qt_service.py                 常驻推理服务（pt / onnx / int8）
│   ├── qt_train.py                   YOLO26-cls 训练 + 事件回传
│   ├── qt_quantize.py                ONNX 导出 + INT8 量化 + 精度对比
│   ├── launch_qtapp.py / predict_qt.py  启动器与命令行推理
│   ├── prepare_samples.py            生成标注样本集（70 张 + 真值表）
│   ├── benchmark.py                  三后端基准测试
│   ├── split_dataset.py              按类别分层 8:2 重新划分 训练集/验证集（--src 原始数据集目录，--seed 42）
│   ├── start_mysql.bat               启动本机 MySQL 8.0（3306）
│   └── train.py / validate.py / predict.py / gen_seed.py
├── sql/                      schema.sql（9 张表 DDL）、seed.sql（基础数据）
├── data/                     旧版 SQLite 文件已弃用（数据全部迁移至 MySQL）
├── models/                   mineral_fp32.onnx、mineral_int8.onnx、classes.json、quant_report.json
├── runs/                     训练输出（mineral_yolo26n_cls-5 为 2026-12-31 在训练集/验证集上新划分数据重训的 100 轮结果；-4 为上一版）
├── datasets/                 训练集/（4510 张，7 类）、验证集/（1130 张，7 类，按类别分层 8:2 划分）、
│                              split_manifest.csv（按类别划分清单）、label_samples/（70 张 + ground_truth.csv）
├── docs/
│   ├── protocol.md           跨语言事件协议
│   ├── er_diagram.md         ER 图与范式说明
│   ├── test_report.md        测试报告（selftest + 基准 + 量化）
│   ├── test_data/benchmark.json
│   └── figures/              架构图、用例图、时序图、ER 图、训练曲线、性能图、界面截图
├── 启动工作台.bat            一键启动（优先工程内 .venv）
└── 启动矿物识别.bat          命令行推理脚本入口
```

数据集原图位于 `E:\free\7类矿物识别图像数据集，一共5640张照片\Minet 5640 Images`（7 类共 5640 张），不随源码提交。

数据集已整理为两个文件夹：

| 文件夹 | 图片数 | 说明 |
|---|---|---|
| `datasets/训练集/<类别>/` | 4510 | 每类按 80% 分层抽取（seed 42） |
| `datasets/验证集/<类别>/` | 1130 | 每类余下 20%，用于验证 / 量化校准 / 精度对比 |

> 说明：第七节实验数据为 2026-12-31 在新划分（训练集 4510 / 验证集 1130）上重训 100 轮、重新量化并在 1130 张验证集上重测的结果；`qt_train.py` 在 `datasets/.yolo_cls` 下建立 `train`/`val` 目录联接指向 `训练集`/`验证集`，`qt_quantize.py` 与 `benchmark.py` 读取 `datasets/验证集`。

## 三、启动

```bat
:: 方式一：双击
启动工作台.bat
:: 方式二：命令行（工程根目录）
.venv\Scripts\python.exe scripts\launch_qtapp.py
```

- 运行环境：Windows + 已构建好的 `qtapp\release\MineralWorkbench.exe`（Qt 运行库已随 `windeployqt` 部署）；Python 侧使用工程内 `.venv`（Python 3.11，复用 Anaconda 现成依赖）。
- 内置账号：`admin / admin123`（系统管理员，全部页签）；`researcher / 123456`（科研人员，仅标注 / 实时推理 / 量化推理 / 数据中心）。
- 依赖数据库：先确保本机 MySQL 8.0 已启动（3306 端口；可双击 `scripts\start_mysql.bat`）。程序首次运行会自动创建 `mineral_workbench` 库、9 张表并写入基础数据（`sql/schema.sql` + `sql/seed.sql`）；默认连接 `127.0.0.1:3306`、`root / 123456`，可用环境变量 `MINERAL_DB_HOST` / `MINERAL_DB_PORT` / `MINERAL_DB_USER` / `MINERAL_DB_PASSWORD` / `MINERAL_DB_NAME` 覆盖。
- `release/` 已随包携带 `sqldrivers/qsqlmysql.dll` 与 `libmysql.dll`、`libssl-3-x64.dll`、`libcrypto-3-x64.dll`。

## 四、功能模块

1. **图像标注**：选择图片目录 → 浏览 → 数字键 1—7 或点击类别按钮标注 → 保存入库（`label_record`）→ 一键导出到训练集。
2. **训练监控**：配置模型 / 轮数 / 批大小 / 输入尺寸 / 设备 / 输出名称 → 启动训练 → 实时损失与 Top-1 曲线、进度条、日志 → 结束写入 `train_record`。
3. **模型量化**：导出 ONNX FP32 → 校准集统计 → 静态 INT8 量化 → 精度 / 耗时 / 体积对比 → 写入 `quant_record`。
4. **图像分析（实时推理 / 量化推理）**：Top-5 概率条、单张耗时；PyTorch / ONNX FP32 / INT8 三后端切换热加载。
5. **数据中心**：标注记录、训练记录、量化记录、推理记录、操作日志五个页签，实时刷新。
6. **权限**：登录 / 修改密码 / 切换账号；`sys_role_menu` 决定页签与菜单可见性；所有关键操作写入 `operation_log`。

## 五、跨语言协议（摘要）

C++ 侧 `PyWorker` 启动 Python 子进程，通过 stdin/stdout 按行收发 JSON，协议消息以 `@@` 开头。推理服务常驻，训练与量化按需启动：

```
{"cmd":"predict","backend":"int8","image":"E:/.../x.jpg","top":5,"id":2}
@@{"id":2,"t":"result","backend":"int8","file":"x.jpg","ms":3.0,"top":[{"name":"malachite","prob":0.9612},{"name":"chrysocolla","prob":0.0213},...]}
```

完整命令、事件类型与示例见 [docs/protocol.md](docs/protocol.md)。

## 六、数据库

MySQL 8.0 数据库 `mineral_workbench`，9 张表：`sys_role`、`sys_user`、`sys_menu`、`sys_role_menu`（RBAC）；`label_record`、`train_record`、`quant_record`、`infer_record`（业务记录）；`operation_log`（审计日志）。建表与基础数据脚本：`sql/schema.sql`、`sql/seed.sql`（admin/researcher 两个账号、6 个菜单与角色授权；`scripts/gen_seed.py` 生成）。陈氏（Chen）E-R 图见 `docs/figures/fig_er.png`，表结构与范式说明见 [docs/er_diagram.md](docs/er_diagram.md)。

## 七、实验与测试数据（实测）

| 推理后端 | 模型体积 | 验证集准确率（1130 张） | 平均耗时 | P95 |
|---|---|---|---|---|
| PyTorch（best.pt） | 3.21 MB | 88.76%（1003 / 1130） | 35.10 ms | 68.68 ms |
| ONNX Runtime FP32 | 6.18 MB | 88.85%（1004 / 1130） | 4.39 ms | 5.39 ms |
| ONNX Runtime INT8 | 1.80 MB | 88.94%（1005 / 1130） | 3.75 ms | 4.56 ms |

- 训练：`runs/mineral_yolo26n_cls-5`（2026-12-31 在训练集 4510 / 验证集 1130 上重训，100 轮用时 57 分 19 秒），YOLO26n-cls，100 epochs，batch 32，imgsz 224，验证集最佳 Top-1 **88.76%**（epoch 100，Top-5 99.56%）。
- 量化：100 张校准，INT8 模型 6.18 MB → 1.80 MB（压缩 70.9%），抽检 100 张准确率不变（84.00%），耗时 21.8 → 18.9 ms（含图片读取与预处理口径）。
- 功能自测：`MineralWorkbench.exe --selftest` 通过（登录与错误密码拦截、按角色页签、标注保存、三后端推理、记录与日志写入），结果见 `docs/figures/ui/selftest.json`。

详见 [docs/test_report.md](docs/test_report.md)。

## 八、文档索引

- 架构图 / 用例图 / 时序图 / 训练曲线 / 性能对比：`docs/figures/*.png`；陈氏 E-R 图：`docs/figures/fig_er.png`
- 界面截图：`docs/figures/ui/*.png`
- 协议：`docs/protocol.md`　ER：`docs/er_diagram.md`　测试：`docs/test_report.md`
- 项目报告：见课程提交的《工程案例项目报告（项目1+项目2）》
