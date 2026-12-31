# -*- coding: utf-8 -*-
"""
YOLO26 矿物识别「图像分类」验证脚本
在验证集（datasets/验证集）上评估训练好的模型，输出 top1/top5 准确率。

用法：
    python validate.py --weights runs/mineral_yolo26n_cls/weights/best.pt [--data ...]
"""
import argparse
import os
from ultralytics import YOLO


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--weights", required=True, help="best.pt 权重路径")
    parser.add_argument("--data", default=None, help="数据目录（默认 datasets/验证集）")
    parser.add_argument("--imgsz", type=int, default=224)
    parser.add_argument("--device", default="0")
    args = parser.parse_args()

    script_dir = os.path.dirname(os.path.abspath(__file__))
    datasets_root = os.path.join(script_dir, "..", "datasets")
    if args.data is None:
        args.data = os.path.join(datasets_root, "验证集")
    args.data = os.path.abspath(args.data)

    model = YOLO(args.weights)
    metrics = model.val(data=args.data, imgsz=args.imgsz, device=args.device)
    print("\n===== 分类验证结果 =====")
    print(f"Top-1 准确率: {metrics.top1:.4f}")
    print(f"Top-5 准确率: {metrics.top5:.4f}")


if __name__ == "__main__":
    main()
