# -*- coding: utf-8 -*-
"""
YOLO26 矿物识别「图像分类」可视化预测窗口

功能：
- 弹出窗口，点击「选择图片」按钮或双击预览区选择图片进行预测
- 显示图片预览 + Top-K 预测类别与置信度

用法（使用 labelme 环境）：
    D:/Anaconda/envs/labelme/python.exe predict.py --weights runs/mineral_yolo26n_cls/weights/best.pt

    也可不传 --weights，脚本会自动定位最新的 best.pt。

依赖：仅使用环境已有的 tkinter + PIL + ultralytics，无需额外安装。
"""
import argparse
import os
import glob
import tkinter as tk
from tkinter import filedialog, messagebox

from PIL import Image, ImageTk

from ultralytics import YOLO


def find_best_pt():
    """自动查找最新的 best.pt 权重。"""
    base = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    candidates = glob.glob(os.path.join(base, "runs", "**", "best.pt"), recursive=True)
    if not candidates:
        return None
    return max(candidates, key=os.path.getmtime)


class PredictApp:
    def __init__(self, root, model, top_k=3):
        self.root = root
        self.model = model
        self.top_k = top_k

        root.title("矿物识别预测")
        root.geometry("720x640")
        root.configure(bg="#f5f5f5")

        # 顶部提示
        tip = tk.Label(
            root,
            text="点击下方「选择图片」按钮，或双击预览区选择图片",
            font=("微软雅黑", 12),
            bg="#f5f5f5", fg="#333",
        )
        tip.pack(pady=10)

        # 图片预览区（支持双击选择）
        self.canvas = tk.Label(root, text="暂无图片\n\n（双击此处选择图片）",
                               font=("微软雅黑", 14), bg="#ffffff",
                               relief="groove", bd=2, fg="#999")
        self.canvas.pack(padx=20, pady=10, fill="both", expand=True)
        self.canvas.bind("<Double-Button-1>", lambda e: self.choose_file())

        # 结果展示区
        self.result_label = tk.Label(root, text="", font=("微软雅黑", 13),
                                     bg="#f5f5f5", fg="#c0392b", justify="left")
        self.result_label.pack(pady=10)

        # 按钮区
        btn_frame = tk.Frame(root, bg="#f5f5f5")
        btn_frame.pack(pady=10)
        tk.Button(btn_frame, text="选择图片", font=("微软雅黑", 11),
                  command=self.choose_file, width=12).pack(side="left", padx=5)
        tk.Button(btn_frame, text="清空", font=("微软雅黑", 11),
                  command=self.clear, width=12).pack(side="left", padx=5)

        self.current_photo = None

    def choose_file(self):
        path = filedialog.askopenfilename(
            title="选择矿物图片",
            filetypes=[("图片文件", "*.jpg *.jpeg *.png *.bmp *.webp"), ("所有文件", "*.*")],
        )
        if path:
            self.predict(path)

    def predict(self, path):
        """加载图片、推理、展示结果。"""
        ext = os.path.splitext(path)[1].lower()
        if ext not in (".jpg", ".jpeg", ".png", ".bmp", ".webp"):
            messagebox.showerror("错误", "不支持的文件格式，请选择图片文件")
            return

        # 显示图片
        try:
            img = Image.open(path)
            img.thumbnail((560, 420))
            self.current_photo = ImageTk.PhotoImage(img)
            self.canvas.configure(image=self.current_photo, text="")
        except Exception as e:
            messagebox.showerror("错误", f"图片加载失败：{e}")
            return

        # 推理
        self.result_label.configure(text="预测中...", fg="#666")
        self.root.update_idletasks()
        try:
            results = self.model.predict(source=path, device=0, verbose=False)
            r = results[0]
            probs = r.probs
            data = probs.data
            k = min(self.top_k, data.shape[0])
            topk_vals, topk_ids = data.topk(k)
        except Exception as e:
            messagebox.showerror("错误", f"预测失败：{e}")
            return

        # 展示结果
        lines = [f"文件名：{os.path.basename(path)}"]
        lines.append("预测结果（Top-%d）：" % k)
        for i, c in zip(topk_ids.tolist(), topk_vals.tolist()):
            name = self.model.names[int(i)]
            lines.append(f"  {name:14s}  置信度 {c:.2%}")
        self.result_label.configure(text="\n".join(lines), fg="#c0392b")

    def clear(self):
        self.current_photo = None
        self.canvas.configure(image="", text="暂无图片\n\n（双击此处选择图片）")
        self.result_label.configure(text="")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--weights", default=None, help="best.pt 权重路径（默认自动查找）")
    parser.add_argument("--top", type=int, default=3, help="显示前 k 个预测类别")
    args = parser.parse_args()

    weights = args.weights
    if weights is None:
        weights = find_best_pt()
    if weights is None or not os.path.isfile(weights):
        print("[ERROR] 未找到权重文件，请用 --weights 指定 best.pt 路径")
        return
    weights = os.path.abspath(weights)

    print(f"加载模型: {weights}")
    model = YOLO(weights)
    print(f"类别数: {len(model.names)}，类别: {list(model.names.values())}")

    root = tk.Tk()
    PredictApp(root, model, top_k=args.top)
    root.mainloop()


if __name__ == "__main__":
    main()
