# 数据库设计与 E-R 说明

- 数据库：MySQL 8.0（InnoDB，utf8mb4），库名 `mineral_workbench`，本机 `127.0.0.1:3306`，默认账号 `root / 123456`（可用环境变量 `MINERAL_DB_HOST`、`MINERAL_DB_PORT`、`MINERAL_DB_USER`、`MINERAL_DB_PASSWORD`、`MINERAL_DB_NAME` 覆盖）；首次启动自动建库建表并写入基础数据
- 建表脚本：`sql/schema.sql`（建库 + 9 张表 + 唯一键/普通索引/外键）
- 基础数据脚本：`sql/seed.sql`（由 `scripts/gen_seed.py` 生成，含 admin / researcher 账号、2 个角色、6 个菜单、角色授权）
- E-R 图：`docs/figures/fig_er.png`（陈氏 Chen 记号）

![E-R 图](figures/fig_er.png)

## 一、表清单

| # | 表名 | 中文 | 主键 | 外键 | 作用 |
|---|---|---|---|---|---|
| 1 | `sys_role` | 角色表 | `role_id` | — | 内置角色 admin / researcher，`role_code` 唯一 |
| 2 | `sys_user` | 用户表 | `user_id`（自增） | `role_id → sys_role.role_id`（RESTRICT） | 登录口令哈希（`sha256("mineral:"+明文)`）、状态、最后登录时间 |
| 3 | `sys_menu` | 菜单表 | `menu_id` | — | 一个菜单对应一个功能页（label/train/infer/quant/int8infer/records），`menu_code` 唯一 |
| 4 | `sys_role_menu` | 角色菜单表 | (`role_id`,`menu_id`) 联合主键 | 两列均为外键（CASCADE） | 角色与菜单的多对多授权 |
| 5 | `operation_log` | 操作日志 | `log_id` | `user_id → sys_user.user_id`（SET NULL） | 模块、动作、明细、结果、时间；`create_time` 建索引 |
| 6 | `label_record` | 标注记录 | `label_id` | — | `image_path` 唯一（同一图片重复标注覆盖），类别、标注人、是否已导出、备注、创建/更新时间 |
| 7 | `train_record` | 训练记录 | `train_id` | — | 输出名、模型、轮数、批大小、输入尺寸、设备、状态、Top-1、最佳权重、操作人、起止时间 |
| 8 | `quant_record` | 量化记录 | `quant_id` | — | 权重、FP32/INT8 路径与体积、两侧准确率、两侧耗时、校准数、评估样本数、操作人 |
| 9 | `infer_record` | 推理记录 | `infer_id` | — | 图片路径、后端（pt/onnx/int8）、预测类别、概率、耗时、操作人、时间 |

索引：唯一键 `uk_role_code`、`uk_username`、`uk_menu_code`、`uk_label_path`；普通索引 `idx_user_role`、`idx_rm_menu`、`idx_log_time`、`idx_log_user`、`idx_label_time`、`idx_train_name`、`idx_quant_time`、`idx_infer_time`、`idx_infer_img`。全部表使用 InnoDB 与 utf8mb4，字段带中文注释。

## 二、实体关系（陈氏 E-R 图中的菱形与基数）

- 角色 —**拥有**— 用户（1 : n）：一个角色可拥有多个用户，一个用户只属于一个角色（`sys_user.role_id` → `sys_role.role_id`）。
- 角色 —**授权**— 菜单（m : n）：通过 `sys_role_menu` 关联，联合主键（role_id, menu_id）。
- 用户 —**产生**— 操作日志（1 : n）：`operation_log.user_id` → `sys_user.user_id`，删除用户时置空。
- 用户 —**标注 / 训练 / 量化 / 推理**— 标注记录 / 训练记录 / 量化记录 / 推理记录（1 : n，逻辑联系）：记录表保存操作人用户名，不设物理外键以保留历史。

## 三、实体关系（表结构说明）


- `sys_role` **1 : N** `sys_user`：一个角色下有多个用户，用户的 `role_id` 非空（`ON UPDATE CASCADE ON DELETE RESTRICT`，仍有用户引用时不允许删除角色）。
- `sys_role` **N : M** `sys_menu`：通过 `sys_role_menu` 关联；`sys_role_menu` 只含两个外键列，联合主键唯一标识一条授权。
- `sys_user` **1 : N** `operation_log`：用户删除后日志保留，`user_id` 置空（`ON DELETE SET NULL`），日志正文另有 `username` 冗余用于留痕。
- 四张业务表 `label_record`、`train_record`、`quant_record`、`infer_record` 各自独立，通过 `annotator` / `operator` 记录操作人用户名（逻辑对应 `sys_user.username`），不设物理外键，避免用户改名或删除后历史记录失效。

## 四、第三范式说明

1. **1NF**：所有字段均为原子值，无重复列组；一行一实体，标注记录以 `image_path` 唯一约束防重复。
2. **2NF**：所有表主键均为单列代理键（`sys_role_menu` 为联合主键，但其非主属性只有“是否存在授权”，不存在部分依赖）。
3. **3NF**：非主属性之间不存在传递依赖——例如角色名称只在 `sys_role`，用户表只存 `role_id`；菜单名称只在 `sys_menu`；训练/量化/推理记录中的模型名、路径、指标都只依赖各自的记录主键，不依赖其他非主属性。业务表中冗余保存的 `username` 属于有意的历史快照字段（保留审计语义），不参与业务判断。

## 五、基础数据

| 项目 | 内容 |
|---|---|
| 角色 | `admin`（系统管理员，6 个菜单全部授权）、`researcher`（科研人员，授权 label / infer / int8infer / records） |
| 账号 | `admin / admin123`、`researcher / 123456`（数据库中保存 SHA-256 摘要，不存明文） |
| 菜单 | 图像标注、训练监控、实时推理、模型量化、量化推理、数据中心（`sys_menu.route` 与页面标识一致） |

## 六、初始化方式

- 程序启动（`Database::open()`）：使用 Qt `QMYSQL` 驱动（插件 `qtapp/release/sqldrivers/qsqlmysql.dll`，随程序打包 `libmysql.dll`、`libssl-3-x64.dll`、`libcrypto-3-x64.dll`）连接 `127.0.0.1:3306`；若 `mineral_workbench` 库不存在则先创建（`CREATE DATABASE IF NOT EXISTS … utf8mb4`）；若库中尚无 `sys_user` 表，则依次执行工程根目录下的 `sql/schema.sql` 与 `sql/seed.sql` 完成建表与基础数据写入。
- 手工重建：执行 `mysql -h127.0.0.1 -uroot -p123456 < sql/schema.sql` 与 `mysql -h127.0.0.1 -uroot -p123456 < sql/seed.sql`；或删除库后重新启动程序（`DROP DATABASE mineral_workbench`）。
- `sql/seed.sql` 由 `scripts/gen_seed.py` 生成，四张业务表与操作日志的演示数据由程序运行产生（标注、训练、量化、推理各操作自动写入）。
- 本机 MySQL 8.0.46 服务（端口 3306）如未启动，可先运行 `scripts/start_mysql.bat`（复用工作区 `kygl-system/tools/mysql-8.0.46-winx64` 实例）。
