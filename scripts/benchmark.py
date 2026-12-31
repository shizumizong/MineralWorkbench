# -*- coding: utf-8 -*-
"""在验证集（datasets/验证集）上对比 PyTorch / ONNX FP32 / ONNX INT8 三个模型：
   准确率 Top-1、单张推理耗时（均值/P50/P95）、模型体积。
   结果写入 docs/test_data/benchmark.json，供报告“性能指标”章节使用。
"""
import glob
import json
import os
import statistics
import time

import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
IMGSZ = 224
CLASSES = ["biotite", "bornite", "chrysocolla", "malachite", "muscovite", "pyrite", "quartz"]


def collect(split):
    out = []
    for ci, c in enumerate(CLASSES):
        for f in sorted(glob.glob(os.path.join(ROOT, "datasets", "验证集", c, "*"))):
            if os.path.splitext(f)[1].lower() in (".jpg", ".jpeg", ".png", ".bmp"):
                out.append((f, ci))
    return out


def preprocess(path):
    im = Image.open(path).convert("RGB")
    w, h = im.size
    s = IMGSZ / min(w, h)
    if abs(s - 1.0) > 1e-6:
        im = im.resize((max(1, round(w * s)), max(1, round(h * s))), Image.BILINEAR)
    w, h = im.size
    l, t = (w - IMGSZ) // 2, (h - IMGSZ) // 2
    im = im.crop((l, t, l + IMGSZ, t + IMGSZ))
    a = np.asarray(im, dtype=np.float32) / 255.0
    return np.ascontiguousarray(a.transpose(2, 0, 1)[None, ...])


def stats(ms):
    s = sorted(ms)
    n = len(s)
    return {
        "avg_ms": round(sum(s) / n, 2),
        "p50_ms": round(statistics.median(s), 2),
        "p95_ms": round(s[min(n - 1, int(n * 0.95))], 2),
    }


def eval_onnx(path, items):
    import onnxruntime as ort

    so = ort.SessionOptions()
    so.intra_op_num_threads = 4
    so.graph_optimization_level = ort.GraphOptimizationLevel.ORT_ENABLE_ALL
    sess = ort.InferenceSession(path, sess_options=so, providers=["CPUExecutionProvider"])
    x0 = preprocess(items[0][0])
    for _ in range(5):
        sess.run(None, {"images": x0})
    correct, ms, per_class_ok, per_class_n = 0, [], [0] * len(CLASSES), [0] * len(CLASSES)
    for f, ci in items:
        x = preprocess(f)
        t0 = time.perf_counter()
        out = sess.run(None, {"images": x})[0][0]
        ms.append((time.perf_counter() - t0) * 1000)
        pred = int(out.argmax())
        per_class_n[ci] += 1
        if pred == ci:
            correct += 1
            per_class_ok[ci] += 1
    res = {"size_mb": round(os.path.getsize(path) / 1e6, 2), "accuracy": round(correct / len(items), 4),
           "correct": correct, "total": len(items),
           "per_class_acc": {c: round(per_class_ok[i] / max(1, per_class_n[i]), 4) for i, c in enumerate(CLASSES)}}
    res.update(stats(ms))
    return res


def eval_pt(path, items):
    from ultralytics import YOLO

    model = YOLO(path)
    # 预热
    for _ in range(2):
        model.predict(source=items[0][0], imgsz=IMGSZ, device=0, verbose=False)
    correct, ms, per_class_ok, per_class_n = 0, [], [0] * len(CLASSES), [0] * len(CLASSES)
    for i, (f, ci) in enumerate(items):
        t0 = time.perf_counter()
        r = model.predict(source=f, imgsz=IMGSZ, device=0, verbose=False)[0]
        ms.append((time.perf_counter() - t0) * 1000)
        pred = int(r.probs.top1)
        per_class_n[ci] += 1
        if pred == ci:
            correct += 1
            per_class_ok[ci] += 1
    res = {"size_mb": round(os.path.getsize(path) / 1e6, 2), "accuracy": round(correct / len(items), 4),
           "correct": correct, "total": len(items),
           "per_class_acc": {c: round(per_class_ok[i] / max(1, per_class_n[i]), 4) for i, c in enumerate(CLASSES)}}
    res.update(stats(ms))
    return res


def main():
    test = collect("val")
    print("val images:", len(test))
    out = {"imgsz": IMGSZ, "test_images": len(test), "classes": CLASSES}
    # 自动选择最新一次完整训练（排除 smoke 测试）的 best.pt
    runs_root = os.path.join(ROOT, "runs")
    cands = [os.path.join(runs_root, d) for d in os.listdir(runs_root)
             if os.path.isfile(os.path.join(runs_root, d, "weights", "best.pt")) and "smoke" not in d]
    run_dir = max(cands, key=os.path.getmtime)
    pt_path = os.path.join(run_dir, "weights", "best.pt")
    onnx_path = os.path.join(ROOT, "models", "mineral_fp32.onnx")
    int8_path = os.path.join(ROOT, "models", "mineral_int8.onnx")

    print("evaluating pt ...")
    out["pt"] = eval_pt(pt_path, test)
    out["pt"]["path"] = os.path.relpath(pt_path, ROOT).replace("\\", "/")
    print(json.dumps(out["pt"], ensure_ascii=False))
    print("evaluating onnx fp32 ...")
    out["onnx_fp32"] = eval_onnx(onnx_path, test)
    out["onnx_fp32"]["path"] = "models/mineral_fp32.onnx"
    print(json.dumps(out["onnx_fp32"], ensure_ascii=False))
    print("evaluating onnx int8 ...")
    out["onnx_int8"] = eval_onnx(int8_path, test)
    out["onnx_int8"]["path"] = "models/mineral_int8.onnx"
    print(json.dumps(out["onnx_int8"], ensure_ascii=False))

    os.makedirs(os.path.join(ROOT, "docs", "test_data"), exist_ok=True)
    dst = os.path.join(ROOT, "docs", "test_data", "benchmark.json")
    with open(dst, "w", encoding="utf-8") as f:
        json.dump(out, f, ensure_ascii=False, indent=2)
    print("saved", dst)


if __name__ == "__main__":
    main()
