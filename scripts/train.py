# -*- coding: utf-8 -*-
"""
YOLO26 矿物识别「图像分类」训练脚本

任务：7 类矿物图像分类（数据按类别文件夹组织，无需标注框）

用法（使用 labelme 环境，已含 ultralytics + GPU 版 torch）：
    D:/Anaconda/envs/labelme/python.exe train.py [--model yolo26-cls.yaml] [--epochs 100] [--imgsz 224] [--batch 32] [--device 0]

模型说明：
    --model yolo26-cls.yaml   从零训练（不联网，默认，用 yaml 建模型）
    --model yolo26n-cls.pt    用 ImageNet 预训练权重（首次需联网下载，约 5MB）

数据集目录结构（分类任务标准格式，项目内以 训练集/验证集 两个文件夹保存）：
    datasets/训练集/<class>/xxx.jpg
    datasets/验证集/<class>/xxx.jpg
（训练时脚本会在 datasets/.yolo_cls 下建立 train/val 目录联接供 ultralytics 读取）
"""
import sys
import argparse
import os
from ultralytics import YOLO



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
    parser = argparse.ArgumentParser()
    parser.add_argument("--model", default="yolo26-cls.yaml", help="分类模型（yaml=从零训练，pt=预训练）")
    parser.add_argument("--data", default=None, help="训练数据目录（默认 datasets/.yolo_cls，联接 训练集/验证集）")
    parser.add_argument("--epochs", type=int, default=100)
    parser.add_argument("--imgsz", type=int, default=224, help="分类任务推荐 224")
    parser.add_argument("--batch", type=int, default=32)
    parser.add_argument("--device", default="0", help="0 为 GPU，cpu 为 CPU")
    parser.add_argument("--workers", type=int, default=4)
    parser.add_argument("--project", default=None, help="训练输出根目录")
    parser.add_argument("--name", default="mineral_yolo26n_cls", help="本次训练名称")
    args = parser.parse_args()

    script_dir = os.path.dirname(os.path.abspath(__file__))
    datasets_root = os.path.join(script_dir, "..", "datasets")
    if args.data is None:
        # 分类任务 data 参数直接指向包含 train/val 子目录的根（由 训练集/验证集 联接而成）
        args.data = cls_data_root(os.path.dirname(datasets_root))
    if args.project is None:
        args.project = os.path.join(script_dir, "..", "runs")

    args.data = os.path.abspath(args.data)
    args.project = os.path.abspath(args.project)

    print(f"数据目录: {args.data}")
    print(f"输出目录: {args.project}/{args.name}")

    # 加载 YOLO26 分类预训练模型
    model = YOLO(args.model)

    # 训练
    results = model.train(
        data=args.data,
        epochs=args.epochs,
        imgsz=args.imgsz,
        batch=args.batch,
        device=args.device,
        workers=args.workers,
        project=args.project,
        name=args.name,
    )

    print("训练完成！最佳模型保存在 runs/", args.name, "/weights/best.pt")


if __name__ == "__main__":
    main()
