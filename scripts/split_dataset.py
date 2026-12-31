# -*- coding: utf-8 -*-
"""
数据集划分脚本（训练集 / 验证集）
将 7 类矿物图片按类别分层随机划分为「训练集」与「验证集」两个文件夹：

    datasets/训练集/<class>/xxx.jpg
    datasets/验证集/<class>/xxx.jpg

同时输出 datasets/class_names.txt（类别顺序）与 datasets/split_manifest.csv（划分清单）。
所有图片按类别分别打乱后切分，保证各类别中训练/验证比例一致。

用法：
    python split_dataset.py [--train 0.8] [--seed 42] [--src 原始数据集目录]
"""
import argparse
import csv
import os
import random
import shutil

# 原始数据集根目录（7 个类别文件夹所在位置），可用 --src 覆盖
RAW_DEFAULT = r"E:/free/7类矿物识别图像数据集，一共5640张照片/Minet 5640 Images"
BASE_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

CLASSES = ["biotite", "bornite", "chrysocolla", "malachite",
           "muscovite", "pyrite", "quartz"]

IMG_EXTS = {".jpg", ".jpeg", ".png", ".bmp", ".webp", ".tif", ".tiff"}

TRAIN_DIR = "训练集"
VAL_DIR = "验证集"


def collect_images(class_dir):
    """收集某个类别目录下的所有图片文件名。"""
    return sorted(f for f in os.listdir(class_dir)
                  if os.path.splitext(f)[1].lower() in IMG_EXTS)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--train", type=float, default=0.8, help="训练集比例（默认 0.8，其余为验证集）")
    parser.add_argument("--seed", type=int, default=42)
    parser.add_argument("--src", default=RAW_DEFAULT, help="原始数据集目录（含 7 个类别子目录）")
    parser.add_argument("--out", default=None, help="输出目录，默认为项目下 datasets")
    args = parser.parse_args()

    dataset_root = args.src
    if not os.path.isdir(dataset_root):
        raise SystemExit(f"原始数据集目录不存在：{dataset_root}")
    assert 0.0 < args.train < 1.0, "训练集比例必须在 0 与 1 之间"

    out_root = os.path.abspath(args.out) if args.out else os.path.join(BASE_DIR, "datasets")
    split_dirs = {
        "train": os.path.join(out_root, TRAIN_DIR),
        "val": os.path.join(out_root, VAL_DIR),
    }
    # 重新划分前清空旧的两个目录，避免残留文件造成数据泄漏
    for d in split_dirs.values():
        shutil.rmtree(d, ignore_errors=True)
        os.makedirs(d, exist_ok=True)

    # 若历史版本曾生成 datasets/images（ultralytics 缓存），一并清除缓存文件
    legacy = os.path.join(out_root, "images")
    for cache in ("train.cache", "val.cache", "test.cache"):
        cp = os.path.join(legacy, cache)
        if os.path.isfile(cp):
            os.remove(cp)

    random.seed(args.seed)

    stats = {}
    total = 0
    for cls in CLASSES:
        src_dir = os.path.join(dataset_root, cls)
        if not os.path.isdir(src_dir):
            print(f"[WARN] 未找到类别目录: {src_dir}")
            continue
        imgs = collect_images(src_dir)
        random.shuffle(imgs)
        n = len(imgs)
        n_train = int(n * args.train)
        parts = {"train": imgs[:n_train], "val": imgs[n_train:]}
        for split, files in parts.items():
            dst_dir = os.path.join(split_dirs[split], cls)
            os.makedirs(dst_dir, exist_ok=True)
            for f in files:
                shutil.copy2(os.path.join(src_dir, f), os.path.join(dst_dir, f))
        stats[cls] = {s: len(parts[s]) for s in parts}
        total += n
        print(f"{cls:12s} 总 {n:4d}  -> {TRAIN_DIR} {len(parts['train']):4d} / {VAL_DIR} {len(parts['val']):4d}")

    # 写类别名文件（顺序即 YOLO 类别 id）与划分清单
    with open(os.path.join(out_root, "class_names.txt"), "w", encoding="utf-8") as fp:
        fp.write("\n".join(CLASSES) + "\n")
    manifest = os.path.join(out_root, "split_manifest.csv")
    with open(manifest, "w", encoding="utf-8", newline="") as fp:
        w = csv.writer(fp)
        w.writerow(["class", "train", "val", "total"])
        for cls in CLASSES:
            st = stats[cls]
            w.writerow([cls, st["train"], st["val"], st["train"] + st["val"]])
        w.writerow(["TOTAL", sum(stats[c]["train"] for c in stats), sum(stats[c]["val"] for c in stats), total])

    print("-" * 50)
    print(f"总计图片: {total}")
    print(f"{TRAIN_DIR}: {sum(stats[c]['train'] for c in stats)} 张；{VAL_DIR}: {sum(stats[c]['val'] for c in stats)} 张")
    print(f"类别顺序已写入: {os.path.join(out_root, 'class_names.txt')}")
    print(f"划分清单已写入: {manifest}")
    print("划分完成！")


if __name__ == "__main__":
    main()
