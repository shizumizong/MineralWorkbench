# -*- coding: utf-8 -*-
"""
矿物识别 · 模型量化工作进程（供 Qt 桌面程序调用）

流程：best.pt --(torch.onnx, opset13)--> fp32.onnx --(ORT static INT8, 校准集)--> int8.onnx
最后在验证集上对比 FP32 / INT8 的准确率与单张耗时。

事件（前缀 @@）：
    @@{"t":"stage","name":"export","msg":"加载权重..."}
    @@{"t":"progress","name":"calib","cur":10,"total":100}
    @@{"t":"done","fp32":"...","int8":"...","fp32_mb":6.18,"int8_mb":1.80,
        "acc_fp32":0.92,"acc_int8":0.92,"ms_fp32":37.5,"ms_int8":13.9,"samples":100}
    @@{"t":"error","msg":"..."}
"""
import argparse
import glob
import json
import os
import random
import shutil
import sys
import tempfile
import time
import traceback

sys.stdout.reconfigure(encoding="utf-8", errors="replace")
sys.stderr.reconfigure(encoding="utf-8", errors="replace")


def emit(**kw):
    print("@@" + json.dumps(kw, ensure_ascii=False), flush=True)


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--pt", required=True)
    p.add_argument("--out", default=None)
    p.add_argument("--imgsz", type=int, default=224)
    p.add_argument("--calib", type=int, default=100, help="校准图片数")
    p.add_argument("--samples", type=int, default=100, help="精度对比图片数")
    p.add_argument("--per-channel", action="store_true", default=True)
    args = p.parse_args()

    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    out_dir = os.path.abspath(args.out or os.path.join(root, "models"))
    os.makedirs(out_dir, exist_ok=True)

    # ONNX Runtime 的 C++ 层不认非 ASCII 路径（shape-inference 写临时文件会失败），
    # 所以中间产物统一放在纯 ASCII 的临时目录，最后再拷回工程目录。
    work_dir = os.path.join(tempfile.gettempdir(), "mineral_quant_work")
    shutil.rmtree(work_dir, ignore_errors=True)
    os.makedirs(work_dir, exist_ok=True)
    fp32_work = os.path.join(work_dir, "fp32.onnx")
    int8_work = os.path.join(work_dir, "int8.onnx")

    fp32_path = os.path.join(out_dir, "mineral_fp32.onnx")
    int8_path = os.path.join(out_dir, "mineral_int8.onnx")
    IMGSZ = args.imgsz

    try:
        import numpy as np
        import torch
        import torch.nn as nn
        import onnxruntime as ort
        from onnxruntime.quantization import (CalibrationDataReader, QuantFormat,
                                              QuantType, quantize_static)
        from PIL import Image
        from ultralytics import YOLO

        # ---------- 1. 导出 ONNX ----------
        emit(t="stage", name="export", msg="加载 PyTorch 权重...")
        model = YOLO(args.pt)
        names = model.names
        classes = [names[i] for i in sorted(names)]
        core = model.model.eval()

        class Wrap(nn.Module):
            def __init__(self, inner):
                super().__init__()
                self.inner = inner

            def forward(self, x):
                y = self.inner(x)
                return y[0] if isinstance(y, (tuple, list)) else y

        net = Wrap(core).eval()
        dummy = torch.zeros(1, 3, IMGSZ, IMGSZ)
        emit(t="stage", name="export", msg="torch.onnx.export (opset 13) ...")
        with torch.no_grad():
            torch.onnx.export(net, dummy, fp32_work, input_names=["images"],
                              output_names=["probs"], opset_version=13,
                              do_constant_folding=True, dynamo=False)
        with open(os.path.join(out_dir, "classes.json"), "w", encoding="utf-8") as f:
            json.dump(classes, f, ensure_ascii=False, indent=2)
        emit(t="stage", name="export", msg="导出完成 %.2f MB" % (os.path.getsize(fp32_work) / 1e6))

        # ---------- 2. 数据集 ----------
        val_root = os.path.join(root, "datasets", "验证集")
        pool = []
        for ci, c in enumerate(classes):
            pool += [(f, ci) for f in glob.glob(os.path.join(val_root, c, "*"))]
        if not pool:
            raise RuntimeError("验证集为空，无法校准：%s" % val_root)
        random.seed(0)
        random.shuffle(pool)
        eval_set = pool[:args.samples]
        calib = pool[args.samples:args.samples + args.calib]
        emit(t="stage", name="data", msg="校准 %d 张 / 精度对比 %d 张" % (len(calib), len(eval_set)))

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

        # ---------- 3. 静态 INT8 量化 ----------
        class Reader(CalibrationDataReader):
            def __init__(self, items):
                self.items, self.i = items, 0

            def get_next(self):
                if self.i >= len(self.items):
                    return None
                pth = self.items[self.i][0]
                self.i += 1
                if self.i % 10 == 0 or self.i == len(self.items):
                    emit(t="progress", name="calib", cur=self.i, total=len(self.items))
                return {"images": preprocess(pth)}

            def rewind(self):
                self.i = 0

        emit(t="stage", name="quant", msg="ONNX Runtime 静态 INT8 量化（QDQ, per-channel）...")
        t0 = time.time()
        quantize_static(fp32_work, int8_work, Reader(calib),
                        quant_format=QuantFormat.QDQ, per_channel=True,
                        activation_type=QuantType.QUInt8, weight_type=QuantType.QInt8)
        shutil.copy2(fp32_work, fp32_path)
        shutil.copy2(int8_work, int8_path)
        emit(t="stage", name="quant",
             msg="量化完成 %.1fs，%.2f MB -> %.2f MB" % (
                 time.time() - t0, os.path.getsize(fp32_path) / 1e6,
                 os.path.getsize(int8_path) / 1e6))

        # ---------- 4. FP32 / INT8 精度与速度对比 ----------
        def bench(path):
            # 用内存字节建 session，绕开 ORT 对中文路径的限制
            with open(path, "rb") as f:
                blob = f.read()
            so = ort.SessionOptions()
            so.intra_op_num_threads = 4
            so.graph_optimization_level = ort.GraphOptimizationLevel.ORT_ENABLE_ALL
            sess = ort.InferenceSession(blob, sess_options=so, providers=["CPUExecutionProvider"])
            b0 = preprocess(eval_set[0][0])
            for _ in range(3):
                sess.run(None, {"images": b0})
            ok = 0
            t1 = time.time()
            for f, ci in eval_set:
                out = sess.run(None, {"images": preprocess(f)})[0][0]
                ok += int(out.argmax()) == ci
            return ok / len(eval_set), (time.time() - t1) / len(eval_set) * 1000

        emit(t="stage", name="eval", msg="验证集精度对比中...")
        acc32, ms32 = bench(fp32_path)
        acc8, ms8 = bench(int8_path)

        report = dict(
            fp32=fp32_path, int8=int8_path,
            fp32_mb=round(os.path.getsize(fp32_path) / 1e6, 2),
            int8_mb=round(os.path.getsize(int8_path) / 1e6, 2),
            acc_fp32=round(acc32, 4), acc_int8=round(acc8, 4),
            ms_fp32=round(ms32, 1), ms_int8=round(ms8, 1),
            samples=len(eval_set), calib=len(calib), imgsz=IMGSZ,
            classes=classes,
            weight=os.path.basename(args.pt),
            time=time.strftime("%Y-%m-%d %H:%M"),
        )
        # 落一份报告，Qt 界面重启后可以直接恢复对比表
        with open(os.path.join(out_dir, "quant_report.json"), "w", encoding="utf-8") as f:
            json.dump(report, f, ensure_ascii=False, indent=2)
        emit(t="done", **report)
    except Exception as e:
        emit(t="error", msg=f"{type(e).__name__}: {e}")
        traceback.print_exc()
        sys.exit(1)


if __name__ == "__main__":
    main()
