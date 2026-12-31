# -*- coding: utf-8 -*-
"""生成 MySQL 基础数据脚本 sql/seed.sql。

内容：角色、用户（admin/admin123、researcher/123456）、菜单与角色菜单授权；
      以及来自真实标注样本 / 训练结果 / 量化报告的演示记录。
密码存储：sha256("mineral:" + 明文) 的十六进制串。
"""
import csv
import hashlib
import json
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def h(pwd):
    return hashlib.sha256(("mineral:" + pwd).encode("utf-8")).hexdigest()


def q(v):
    if v is None:
        return "NULL"
    if isinstance(v, (int, float)):
        return str(v)
    return "'" + str(v).replace("\\", "/").replace("'", "''") + "'"


def main():
    lines = [
        "-- 由 scripts/gen_seed.py 生成的 MySQL 基础数据（角色/用户/菜单/演示记录）",
        "-- 数据库：mineral_workbench（执行前请先执行 sql/schema.sql）",
        "SET NAMES utf8mb4;",
        "USE mineral_workbench;",
        "",
    ]

    # ---- 角色 ----
    roles = [
        (1, "admin", "系统管理员", "拥有全部功能与数据权限", 1, 1, "2026-12-01 09:00:00"),
        (2, "researcher", "科研人员", "可进行图像标注、推理分析与查看数据中心", 1, 1, "2026-12-01 09:00:00"),
    ]
    for r in roles:
        lines.append("INSERT INTO sys_role(role_id,role_code,role_name,description,is_builtin,status,create_time) VALUES (%s);"
                     % ",".join(q(x) for x in r))

    # ---- 用户 ----
    users = [
        (1, "admin", h("admin123"), "系统管理员", 1, 1, "2026-12-01 09:05:00"),
        (2, "researcher", h("123456"), "科研人员", 2, 1, "2026-12-01 09:06:00"),
    ]
    for u in users:
        lines.append("INSERT INTO sys_user(user_id,username,password_hash,real_name,role_id,status,create_time) VALUES (%s);"
                     % ",".join(q(x) for x in u))

    # ---- 菜单 ----
    menus = [
        (1, 0, "label", "图像标注", "/label", "tag", 1, 1),
        (2, 0, "train", "训练监控", "/train", "trend", 2, 1),
        (3, 0, "infer", "实时推理", "/infer", "search", 3, 1),
        (4, 0, "quant", "模型量化", "/quant", "compress", 4, 1),
        (5, 0, "int8infer", "量化推理", "/int8infer", "compare", 5, 1),
        (6, 0, "records", "数据中心", "/records", "database", 6, 1),
    ]
    for m in menus:
        lines.append("INSERT INTO sys_menu(menu_id,parent_id,menu_code,menu_name,route,icon,order_no,visible) VALUES (%s);"
                     % ",".join(q(x) for x in m))

    # ---- 角色-菜单 ----
    grants = {1: [1, 2, 3, 4, 5, 6], 2: [1, 3, 5, 6]}
    for rid, mids in grants.items():
        for mid in mids:
            lines.append("INSERT INTO sys_role_menu(role_id,menu_id) VALUES (%d,%d);" % (rid, mid))

    # ---- 标注记录（每个类别 2 张，来自 label_samples/ground_truth.csv）----
    gt_path = os.path.join(ROOT, "datasets", "label_samples", "ground_truth.csv")
    label_dir = os.path.join(ROOT, "datasets", "label_samples")
    seen = {}
    i = 0
    if os.path.isfile(gt_path):
        with open(gt_path, encoding="utf-8") as f:
            for row in csv.DictReader(f):
                c = row["class"]
                if seen.get(c, 0) >= 2:
                    continue
                seen[c] = seen.get(c, 0) + 1
                i += 1
                img = os.path.join(label_dir, row["file"])
                lines.append(
                    "INSERT INTO label_record(image_path,image_name,class_name,annotator,exported,note,create_time,update_time) "
                    "VALUES (%s,%s,%s,'admin',0,'',%s,%s);"
                    % (q(img), q(row["file"]), q(c), q("2026-12-04 09:%02d:00" % (10 + i)), q("2026-12-04 09:%02d:00" % (10 + i))))

    # ---- 训练记录（读取真实训练摘要 train_summary.json；缺失时用默认值）----
    ts_path = os.path.join(ROOT, "docs", "test_data", "train_summary.json")
    tr = {
        "run_name": "mineral_yolo26n_cls-5", "model": "yolo26-cls.yaml", "epochs": 100,
        "batch": 32, "imgsz": 224, "device": "0", "top1": 0.88761,
        "best_weight": "runs/mineral_yolo26n_cls-5/weights/best.pt",
        "started_at": "2026-12-31 15:03:30", "finished_at": "2026-12-31 16:01:00",
    }
    if os.path.isfile(ts_path):
        with open(ts_path, encoding="utf-8") as f:
            tr.update(json.load(f))
    lines.append(
        "INSERT INTO train_record(run_name,model,epochs,batch,imgsz,device,status,top1,best_weight,operator,started_at,finished_at) "
        "VALUES (%s,%s,%s,%s,%s,%s,'已完成',%s,%s,'admin',%s,%s);"
        % (q(tr["run_name"]), q(tr["model"]), tr["epochs"], tr["batch"], tr["imgsz"], q(tr["device"]),
           tr["top1"], q(tr["best_weight"]), q(tr["started_at"]), q(tr["finished_at"])))

    # ---- 量化记录（读取真实 quant_report.json）----
    rp = os.path.join(ROOT, "models", "quant_report.json")
    if os.path.isfile(rp):
        with open(rp, encoding="utf-8") as f:
            r = json.load(f)
        lines.append(
            "INSERT INTO quant_record(weight,fp32_path,int8_path,fp32_mb,int8_mb,acc_fp32,acc_int8,ms_fp32,ms_int8,"
            "samples,calib,imgsz,operator,create_time) VALUES (%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,'admin',%s);"
            % (q(r.get("weight")), q("models/mineral_fp32.onnx"), q("models/mineral_int8.onnx"),
               r.get("fp32_mb"), r.get("int8_mb"), q(r.get("acc_fp32")), q(r.get("acc_int8")),
               r.get("ms_fp32"), r.get("ms_int8"), r.get("samples"), r.get("calib"), r.get("imgsz"),
               q(r.get("time") + ":00" if r.get("time") else None)))

    # ---- 操作日志（演示）----
    last_q = r if os.path.isfile(rp) else {}
    logs = [
        (1, "admin", "系统", "初始化数据库", "执行 schema.sql 与 seed.sql，创建 9 张表与基础数据", "成功", "2026-12-04 09:00:00"),
        (1, "admin", "认证", "登录", "管理员登录工作台", "成功", "2026-12-04 09:05:00"),
        (1, "admin", "标注", "新增标注", "录入 14 条标注样本（7 类各 2 张）", "成功", "2026-12-04 09:24:00"),
        (1, "admin", "训练", "训练完成", "%s 完成 %s 轮训练，验证集 Top-1=%.2f%%"
         % (tr["run_name"], tr["epochs"], float(tr["top1"]) * 100), "成功", tr["finished_at"]),
        (1, "admin", "量化", "量化完成", "导出 FP32 ONNX %.2fMB，静态 INT8 %.2fMB"
         % (float(last_q.get("fp32_mb", 0)), float(last_q.get("int8_mb", 0))), "成功",
         (last_q.get("time") or "2026-12-04 10:58") + ":00" if last_q.get("time") else "2026-12-04 10:58:00"),
        (1, "admin", "系统", "退出登录", "管理员退出工作台", "成功", "2026-12-04 11:10:00"),
    ]
    for (uid, uname, mod, act, detail, res, t) in logs:
        lines.append(
            "INSERT INTO operation_log(user_id,username,module,action,detail,result,create_time) VALUES "
            "(%d,%s,%s,%s,%s,%s,%s);" % (uid, q(uname), q(mod), q(act), q(detail), q(res), q(t)))

    out = os.path.join(ROOT, "sql", "seed.sql")
    with open(out, "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    print("seed rows:", len(lines), "->", out)


if __name__ == "__main__":
    main()
