-- ============================================================
-- 矿物识别工作台（MineralWorkbench）MySQL 建表脚本
-- 数据库：mineral_workbench    字符集：utf8mb4    存储引擎：InnoDB    满足第三范式
-- 说明：共 9 张表，其中 sys_role / sys_user / sys_menu / sys_role_menu
--       构成 RBAC 权限模型；其余 5 张表保存业务数据与操作记录。
-- 执行方式：mysql -h127.0.0.1 -P3306 -uroot -p < sql/schema.sql
-- ============================================================

SET NAMES utf8mb4;

CREATE DATABASE IF NOT EXISTS mineral_workbench
    DEFAULT CHARACTER SET utf8mb4 COLLATE utf8mb4_general_ci;
USE mineral_workbench;

-- 1. 角色表
CREATE TABLE IF NOT EXISTS sys_role (
    role_id     INT           NOT NULL COMMENT '角色ID',
    role_code   VARCHAR(32)   NOT NULL COMMENT '角色编码 admin / researcher',
    role_name   VARCHAR(50)   NOT NULL COMMENT '角色名称',
    description VARCHAR(200)  NULL     COMMENT '角色说明',
    is_builtin  TINYINT       NOT NULL DEFAULT 1 COMMENT '1=内置角色，不可删除',
    status      TINYINT       NOT NULL DEFAULT 1 COMMENT '1=启用 0=停用',
    create_time DATETIME      NOT NULL DEFAULT CURRENT_TIMESTAMP COMMENT '创建时间',
    PRIMARY KEY (role_id),
    UNIQUE KEY uk_role_code (role_code)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='角色表';

-- 2. 用户表（每个用户归属一个角色，role_id 为外键）
CREATE TABLE IF NOT EXISTS sys_user (
    user_id       INT          NOT NULL AUTO_INCREMENT COMMENT '用户ID',
    username      VARCHAR(50)  NOT NULL COMMENT '登录名',
    password_hash CHAR(64)     NOT NULL COMMENT 'sha256("mineral:" + 明文)',
    real_name     VARCHAR(50)  NOT NULL COMMENT '姓名',
    role_id       INT          NOT NULL COMMENT '所属角色',
    status        TINYINT      NOT NULL DEFAULT 1 COMMENT '1=启用 0=停用',
    last_login    DATETIME     NULL COMMENT '最近登录时间',
    create_time   DATETIME     NOT NULL DEFAULT CURRENT_TIMESTAMP COMMENT '创建时间',
    PRIMARY KEY (user_id),
    UNIQUE KEY uk_username (username),
    KEY idx_user_role (role_id),
    CONSTRAINT fk_user_role FOREIGN KEY (role_id) REFERENCES sys_role (role_id)
        ON UPDATE CASCADE ON DELETE RESTRICT
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='用户表';

-- 3. 菜单表（一个菜单对应桌面端一个功能页）
CREATE TABLE IF NOT EXISTS sys_menu (
    menu_id    INT         NOT NULL COMMENT '菜单ID',
    parent_id  INT         NOT NULL DEFAULT 0 COMMENT '父菜单ID，0 为顶级',
    menu_code  VARCHAR(32) NOT NULL COMMENT '菜单编码 label/train/infer/quant/int8infer/records',
    menu_name  VARCHAR(50) NOT NULL COMMENT '菜单名称',
    route      VARCHAR(64) NOT NULL COMMENT '页面标识',
    icon       VARCHAR(32) NULL     COMMENT '图标标识',
    order_no   INT         NOT NULL DEFAULT 0 COMMENT '排序号',
    visible    TINYINT     NOT NULL DEFAULT 1 COMMENT '1=可见 0=隐藏',
    PRIMARY KEY (menu_id),
    UNIQUE KEY uk_menu_code (menu_code)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='菜单表';

-- 4. 角色-菜单关联表（多对多）
CREATE TABLE IF NOT EXISTS sys_role_menu (
    role_id INT NOT NULL COMMENT '角色ID',
    menu_id INT NOT NULL COMMENT '菜单ID',
    PRIMARY KEY (role_id, menu_id),
    KEY idx_rm_menu (menu_id),
    CONSTRAINT fk_rm_role FOREIGN KEY (role_id) REFERENCES sys_role (role_id) ON DELETE CASCADE,
    CONSTRAINT fk_rm_menu FOREIGN KEY (menu_id) REFERENCES sys_menu (menu_id) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='角色菜单关联表';

-- 5. 操作日志表（登录、训练、量化、标注、导出等关键操作审计）
CREATE TABLE IF NOT EXISTS operation_log (
    log_id      INT          NOT NULL AUTO_INCREMENT COMMENT '日志ID',
    user_id     INT          NULL COMMENT '操作人ID',
    username    VARCHAR(50)  NOT NULL COMMENT '操作人登录名',
    module      VARCHAR(30)  NOT NULL COMMENT '功能模块',
    action      VARCHAR(50)  NOT NULL COMMENT '动作',
    detail      VARCHAR(500) NULL COMMENT '详情',
    result      VARCHAR(20)  NOT NULL DEFAULT '成功' COMMENT '结果',
    create_time DATETIME     NOT NULL DEFAULT CURRENT_TIMESTAMP COMMENT '时间',
    PRIMARY KEY (log_id),
    KEY idx_log_time (create_time),
    KEY idx_log_user (user_id),
    CONSTRAINT fk_log_user FOREIGN KEY (user_id) REFERENCES sys_user (user_id)
        ON UPDATE CASCADE ON DELETE SET NULL
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='操作日志表';

-- 6. 标注记录表（一张图片一条当前标注，image_path 唯一）
CREATE TABLE IF NOT EXISTS label_record (
    label_id    INT          NOT NULL AUTO_INCREMENT COMMENT '标注ID',
    image_path  VARCHAR(500) NOT NULL COMMENT '图片绝对路径',
    image_name  VARCHAR(128) NOT NULL COMMENT '图片文件名',
    class_name  VARCHAR(30)  NOT NULL COMMENT '矿物类别',
    annotator   VARCHAR(50)  NOT NULL COMMENT '标注人',
    exported    TINYINT      NOT NULL DEFAULT 0 COMMENT '1=已导出到训练集',
    note        VARCHAR(255) NULL COMMENT '备注',
    create_time DATETIME     NOT NULL DEFAULT CURRENT_TIMESTAMP COMMENT '创建时间',
    update_time DATETIME     NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP COMMENT '更新时间',
    PRIMARY KEY (label_id),
    UNIQUE KEY uk_label_path (image_path),
    KEY idx_label_time (update_time)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='标注记录表';

-- 7. 训练记录表
CREATE TABLE IF NOT EXISTS train_record (
    train_id    INT          NOT NULL AUTO_INCREMENT COMMENT '训练ID',
    run_name    VARCHAR(100) NOT NULL COMMENT '任务名',
    model       VARCHAR(100) NOT NULL COMMENT '模型',
    epochs      INT          NOT NULL COMMENT '训练轮数',
    batch       INT          NOT NULL COMMENT '批大小',
    imgsz       INT          NOT NULL COMMENT '输入尺寸',
    device      VARCHAR(20)  NULL COMMENT '训练设备',
    status      VARCHAR(20)  NOT NULL DEFAULT '运行中' COMMENT '运行中/已完成/已停止/失败',
    top1        DOUBLE       NULL COMMENT '验证集最佳 Top-1',
    best_weight VARCHAR(255) NULL COMMENT '最佳权重路径',
    operator    VARCHAR(50)  NULL COMMENT '操作人',
    started_at  DATETIME     NOT NULL DEFAULT CURRENT_TIMESTAMP COMMENT '开始时间',
    finished_at DATETIME     NULL COMMENT '结束时间',
    PRIMARY KEY (train_id),
    KEY idx_train_name (run_name)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='训练记录表';

-- 8. 量化记录表
CREATE TABLE IF NOT EXISTS quant_record (
    quant_id    INT          NOT NULL AUTO_INCREMENT COMMENT '量化ID',
    weight      VARCHAR(100) NULL COMMENT '源权重文件名',
    fp32_path   VARCHAR(255) NULL COMMENT 'ONNX FP32 路径',
    int8_path   VARCHAR(255) NULL COMMENT 'ONNX INT8 路径',
    fp32_mb     DOUBLE       NULL COMMENT 'FP32 体积(MB)',
    int8_mb     DOUBLE       NULL COMMENT 'INT8 体积(MB)',
    acc_fp32    DOUBLE       NULL COMMENT 'FP32 准确率',
    acc_int8    DOUBLE       NULL COMMENT 'INT8 准确率',
    ms_fp32     DOUBLE       NULL COMMENT 'FP32 平均耗时(ms)',
    ms_int8     DOUBLE       NULL COMMENT 'INT8 平均耗时(ms)',
    samples     INT          NULL COMMENT '对比样本数',
    calib       INT          NULL COMMENT '校准样本数',
    imgsz       INT          NULL COMMENT '输入尺寸',
    operator    VARCHAR(50)  NULL COMMENT '操作人',
    create_time DATETIME     NOT NULL DEFAULT CURRENT_TIMESTAMP COMMENT '时间',
    PRIMARY KEY (quant_id),
    KEY idx_quant_time (create_time)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='量化记录表';

-- 9. 推理记录表
CREATE TABLE IF NOT EXISTS infer_record (
    infer_id    INT          NOT NULL AUTO_INCREMENT COMMENT '推理ID',
    image_path  VARCHAR(500) NOT NULL COMMENT '图片路径',
    backend     VARCHAR(20)  NOT NULL COMMENT 'pt / onnx / int8',
    pred_class  VARCHAR(30)  NOT NULL COMMENT '预测类别',
    pred_prob   DOUBLE       NULL COMMENT '置信度',
    ms          DOUBLE       NULL COMMENT '推理耗时(ms)',
    operator    VARCHAR(50)  NULL COMMENT '操作人',
    create_time DATETIME     NOT NULL DEFAULT CURRENT_TIMESTAMP COMMENT '时间',
    PRIMARY KEY (infer_id),
    KEY idx_infer_time (create_time),
    KEY idx_infer_img (image_path(191))
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='推理记录表';
