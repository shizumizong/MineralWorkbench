# -*- coding: utf-8 -*-
"""
矿物识别 · 常驻推理服务（供 Qt 桌面程序用 stdin/stdout 通信）

一次加载模型，之后每张图片只需一次前向，避免反复启动进程的开销。
按行收发 JSON，输出行以 @@ 开头，便于与库自身的日志区分。

请求（stdin，每行一个 JSON）：
    {"cmd":"load","backend":"pt|onnx|int8","path":"可选"}
    {"cmd":"predict","backend":"int8","image":"D:/a.jpg","top":5}
    {"cmd":"info"}
    {"cmd":"quit"}

响应（stdout）：
    @@{"t":"ready","classes":["biotite",...],"imgsz":224}
    @@{"t":"loaded","backend":"int8","ms":123.4,"path":"..."}
    @@{"t":"result","backend":"int8","file":"a.jpg","ms":13.9,
       "top":[{"name":"quartz","prob":0.8734}, ...]}
    @@{"t":"error","msg":"..."}
"""
import argparse
import glob
import json
import os
import sys
import time

sys.stdout.reconfigure(encoding="utf-8", errors="replace")
sys.stderr.reconfigure(encoding="utf-8", errors="replace")

IMGSZ = 224
TOP_K = 5


def emit(**kw):
    print("@@" + json.dumps(kw, ensure_ascii=False), flush=True)


def log(msg):
    print(f"[svc] {msg}", flush=True)


def _epochs_of(run_dir):
    """读 runs/<name>/args.yaml 里的 epochs，用来识别只是试跑几轮的临时权重。"""
    try:
        with open(os.path.join(run_dir, "args.yaml"), "r", encoding="utf-8", errors="replace") as f:
            for line in f:
                if line.startswith("epochs:"):
                    return int(line.split(":", 1)[1].strip())
    except Exception:
        pass
    return -1


def pick_weight(root):
    """默认权重：训练轮数最多的 best.pt（同轮数取最新）。

    只按修改时间挑，会选到刚用界面试跑 1~2 轮的临时权重，精度通常只有三成。
    """
    cands = glob.glob(os.path.join(root, "runs", "**", "best.pt"), recursive=True)
    if not cands:
        return None
    best, best_key = None, None
    for p in cands:
        run_dir = os.path.dirname(os.path.dirname(p))
        key = (_epochs_of(run_dir), os.path.getmtime(p))
        if best_key is None or key > best_key:
            best, best_key = p, key
    return best


class Service:
    def __init__(self, args):
        self.args = args
        self.imgsz = args.imgsz
        self.classes = None
        self._pt = None
        self._sessions = {}
        self._np = None
        self._Image = None

    # ---------- 模型 ----------
    def resolve(self, backend, path=None):
        if path:
            return path
        if backend == "pt":
            if self.args.pt:
                return self.args.pt
            return pick_weight(self.args.root)
        if backend == "onnx":
            return self.args.onnx
        if backend == "int8":
            return self.args.int8
        return None

    def ensure_np(self):
        if self._np is None:
            import numpy as np
            from PIL import Image
            self._np, self._Image = np, Image
        return self._np, self._Image

    def load_classes(self):
        if self.classes:
            return
        p = os.path.join(os.path.dirname(self.args.int8), "classes.json")
        if os.path.isfile(p):
            with open(p, encoding="utf-8") as f:
                self.classes = json.load(f)
        else:
            self.classes = []

    def load(self, backend, path=None):
        self.ensure_np()
        path = self.resolve(backend, path)
        if not path or not os.path.isfile(path):
            raise FileNotFoundError(f"模型不存在: {path}")
        t0 = time.time()
        if backend == "pt":
            from ultralytics import YOLO
            self._pt = YOLO(path)
            names = self._pt.names
            self.classes = [names[i] for i in sorted(names)]
        else:
            import onnxruntime as ort
            so = ort.SessionOptions()
            so.intra_op_num_threads = self.args.threads
            so.graph_optimization_level = ort.GraphOptimizationLevel.ORT_ENABLE_ALL
            self._sessions[backend] = ort.InferenceSession(
                path, sess_options=so, providers=["CPUExecutionProvider"])
            self.load_classes()
        return path, (time.time() - t0) * 1000

    def preprocess(self, path):
        np, Image = self.ensure_np()
        im = Image.open(path).convert("RGB")
        w, h = im.size
        s = self.imgsz / min(w, h)
        if abs(s - 1.0) > 1e-6:
            im = im.resize((max(1, round(w * s)), max(1, round(h * s))), Image.BILINEAR)
        w, h = im.size
        l, t = (w - self.imgsz) // 2, (h - self.imgsz) // 2
        im = im.crop((l, t, l + self.imgsz, t + self.imgsz))
        a = np.asarray(im, dtype=np.float32) / 255.0
        return np.ascontiguousarray(a.transpose(2, 0, 1)[None, ...])

    def predict(self, backend, image, top=TOP_K):
        if not os.path.isfile(image):
            raise FileNotFoundError(f"图片不存在: {image}")
        # 先把模型准备好，计时只统计真正的推理
        if backend == "pt":
            if self._pt is None:
                self.load("pt")
        elif backend not in self._sessions:
            self.load(backend)
        t0 = time.time()
        if backend == "pt":
            r = self._pt.predict(source=image, imgsz=self.imgsz, device=self.args.device,
                                 verbose=False)[0]
            probs = r.probs.data.cpu().numpy()
        else:
            x = self.preprocess(image)
            probs = self._sessions[backend].run(None, {"images": x})[0][0]
            # 该模型的输出本身就是 softmax 概率；只有拿到 logits 时才补 softmax
            if abs(float(self._np.sum(probs)) - 1.0) > 1e-2:
                e = self._np.exp(probs - probs.max())
                probs = e / e.sum()
        ms = (time.time() - t0) * 1000
        idx = probs.argsort()[::-1][:top]
        items = [{"name": self.classes[int(i)] if self.classes else str(int(i)),
                  "prob": round(float(probs[int(i)]), 6)} for i in idx]
        return {"t": "result", "backend": backend, "file": os.path.basename(image),
                "ms": round(ms, 1), "top": items}


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--root", default=os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    p.add_argument("--pt", default=None)
    p.add_argument("--onnx", default=None)
    p.add_argument("--int8", default=None)
    p.add_argument("--imgsz", type=int, default=224)
    p.add_argument("--device", default="cpu")
    p.add_argument("--threads", type=int, default=4)
    args = p.parse_args()

    if args.onnx is None:
        args.onnx = os.path.join(args.root, "models", "mineral_fp32.onnx")
    if args.int8 is None:
        args.int8 = os.path.join(args.root, "models", "mineral_int8.onnx")

    svc = Service(args)
    try:
        svc.load_classes()
    except Exception:
        pass
    emit(t="ready", classes=svc.classes or [], imgsz=args.imgsz,
         onnx=os.path.isfile(args.onnx), int8=os.path.isfile(args.int8))

    for line in sys.stdin:
        line = line.strip()
        if not line:
            continue
        rid = None
        try:
            req = json.loads(line)
            rid = req.get("id")          # Qt 端靠这个 id 把响应配给对应的请求
            cmd = req.get("cmd")

            if cmd == "quit":
                break
            if cmd == "load":
                backend = req.get("backend", "int8")
                path, ms = svc.load(backend, req.get("path"))
                resp = {"t": "loaded", "backend": backend, "path": path, "ms": round(ms, 1)}
            elif cmd == "predict":
                backend = req.get("backend", "int8")
                resp = svc.predict(backend, req["image"], int(req.get("top", TOP_K)))
            elif cmd == "info":
                resp = {"t": "info", "classes": svc.classes or [], "imgsz": args.imgsz,
                        "loaded": [k for k in ("pt",) if svc._pt] + list(svc._sessions)}
            else:
                resp = {"t": "error", "msg": f"未知命令: {cmd}"}
        except Exception as e:
            import traceback
            traceback.print_exc()
            resp = {"t": "error", "msg": f"{type(e).__name__}: {e}"}

        if rid is not None:
            resp["id"] = rid
        emit(**resp)


if __name__ == "__main__":
    main()
