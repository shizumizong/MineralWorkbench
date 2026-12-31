# -*- coding: utf-8 -*-
"""
矿物识别 · 训练工作进程（供 Qt 桌面程序调用）

与普通 train.py 的区别：每个 epoch 结束时向 stdout 输出一行结构化事件，
Qt 端解析后实时刷新曲线，其余 ultralytics 原生输出照常打印（作为日志）。

事件格式（前缀 @@ 便于与日志区分）：
    @@{"t":"start","model":"...","epochs":100,"imgsz":224,"device":"0"}
    @@{"t":"epoch","e":1,"loss":0.9123,"top1":0.71,"top5":0.95,"lr":0.001,"sec":26.3}
    @@{"t":"done","best":".../best.pt","top1":0.88,"best_epoch":98}
    @@{"t":"error","msg":"..."}
"""
import argparse
import json
import os
import sys
import time
import traceback

sys.stdout.reconfigure(encoding="utf-8", errors="replace")
sys.stderr.reconfigure(encoding="utf-8", errors="replace")


def emit(**kw):
    print("@@" + json.dumps(kw, ensure_ascii=False), flush=True)


def scalar(v):
    """把 tensor / list / dict / 标量统一成一个 float，取不到就返回 None。

    ultralytics 不同版本里 trainer.tloss 可能是 tensor、list 或
    {"loss": tensor} 这样的字典，这里统一兜住。
    """
    try:
        if v is None:
            return None
        if isinstance(v, dict):
            vals = [scalar(x) for x in v.values()]
            vals = [x for x in vals if x is not None]
            return float(sum(vals)) if vals else None
        if isinstance(v, (list, tuple)):
            vals = [scalar(x) for x in v if x is not None]
            vals = [x for x in vals if x is not None]
            return float(sum(vals)) if vals else None
        if hasattr(v, "numel") and hasattr(v, "mean"):
            if v.numel() == 0:
                return None
            return float(v.mean().item() if hasattr(v.mean(), "item") else v.mean())
        return float(v)
    except Exception:
        return None



def cls_data_root(root):
    """ultralytics 分类要求数据根目录下为 train/val 两个子目录。
    在 datasets/.yolo_cls 下用目录联接（junction）把 datasets/训练集、datasets/验证集
    映射为 train、val，不改动真实数据集目录结构。"""
    adapter = os.path.join(root, "datasets", ".yolo_cls")
    os.makedirs(adapter, exist_ok=True)
    for link_name, real_name in (("train", "训练集"), ("val", "验证集")):
        link = os.path.join(adapter, link_name)
        target = os.path.join(root, "datasets", real_name)
        if os.path.exists(link):
            continue
        try:
            import _winapi
            _winapi.CreateJunction(target, link)
        except Exception:
            import subprocess
            subprocess.run(["cmd", "/c", "mklink", "/J", link, target], check=True, capture_output=True)
    return adapter

def main():
    p = argparse.ArgumentParser()
    p.add_argument("--model", default="yolo26-cls.yaml")
    p.add_argument("--data", default=None)
    p.add_argument("--epochs", type=int, default=10)
    p.add_argument("--imgsz", type=int, default=224)
    p.add_argument("--batch", type=int, default=32)
    p.add_argument("--device", default="0")
    p.add_argument("--workers", type=int, default=4)
    p.add_argument("--project", default=None)
    p.add_argument("--name", default="mineral_qt")
    args = p.parse_args()

    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    data = os.path.abspath(args.data or cls_data_root(root))
    project = os.path.abspath(args.project or os.path.join(root, "runs"))

    # 相对路径的模型名交给 ultralytics 自己解析（yaml 在包内、pt 在工作目录）
    emit(t="start", model=args.model, data=data, epochs=args.epochs,
         imgsz=args.imgsz, device=args.device, project=project, name=args.name)

    try:
        from ultralytics import YOLO
        t0 = time.time()
        model = YOLO(args.model)

        emitted = {"epoch": 0}

        def on_fit_epoch_end(trainer):
            try:
                e = int(trainer.epoch) + 1
                if e <= emitted["epoch"]:
                    return          # 训练结束后的最后一次验证会重复触发，跳过
                emitted["epoch"] = e
                m = trainer.metrics or {}
                top1 = scalar(m.get("metrics/accuracy_top1"))
                top5 = scalar(m.get("metrics/accuracy_top5"))
                loss = scalar(getattr(trainer, "tloss", None))
                lr = None
                try:
                    lr = float(trainer.optimizer.param_groups[0]["lr"])
                except Exception:
                    pass
                emit(t="epoch", e=int(trainer.epoch) + 1,
                     loss=round(loss, 6) if loss is not None else None,
                     top1=round(top1, 6) if top1 is not None else None,
                     top5=round(top5, 6) if top5 is not None else None,
                     lr=lr, sec=round(time.time() - t0, 1))
            except Exception as e:      # 回调里绝不抛异常，避免中断训练
                print(f"[qt] 事件回调异常: {type(e).__name__}: {e}", flush=True)

        model.add_callback("on_fit_epoch_end", on_fit_epoch_end)
        model.train(data=data, epochs=args.epochs, imgsz=args.imgsz, batch=args.batch,
                    device=args.device, workers=args.workers, project=project,
                    name=args.name, exist_ok=False, verbose=True)

        best = os.path.join(project, args.name, "weights", "best.pt")
        top1 = None
        try:
            top1 = float(getattr(model.trainer, "metrics", {}).get("metrics/accuracy_top1"))
        except Exception:
            pass
        emit(t="done", best=best, top1=top1, sec=round(time.time() - t0, 1))
    except Exception as e:
        emit(t="error", msg=f"{type(e).__name__}: {e}")
        traceback.print_exc()
        sys.exit(1)


if __name__ == "__main__":
    main()
