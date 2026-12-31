# -*- coding: utf-8 -*-
"""从原始 7 类矿物数据集中抽取小规模「未标注样本集」，供标注工具模块演示与测试。

输出：
    datasets/label_samples/L001.jpg ...   （文件名已脱敏，不含类别信息）
    datasets/label_samples/ground_truth.csv （文件名,真实类别，仅用于自动化测试与种子数据）
"""
import csv
import os
import random
import shutil

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RAW = r"E:\free\7类矿物识别图像数据集，一共5640张照片\Minet 5640 Images"
OUT = os.path.join(ROOT, "datasets", "label_samples")
CLASSES = ["biotite", "bornite", "chrysocolla", "malachite", "muscovite", "pyrite", "quartz"]
PER_CLASS = 10
EXTS = {".jpg", ".jpeg", ".png", ".bmp"}
SEED = 42


def main():
    random.seed(SEED)
    if os.path.isdir(OUT):
        shutil.rmtree(OUT)
    os.makedirs(OUT, exist_ok=True)

    picked = []
    for c in CLASSES:
        d = os.path.join(RAW, c)
        files = sorted(f for f in os.listdir(d) if os.path.splitext(f)[1].lower() in EXTS)
        for f in random.sample(files, PER_CLASS):
            picked.append((os.path.join(d, f), c))
    random.shuffle(picked)

    rows = []
    for i, (src, c) in enumerate(picked, 1):
        ext = os.path.splitext(src)[1].lower()
        name = "L%03d%s" % (i, ext)
        shutil.copyfile(src, os.path.join(OUT, name))
        rows.append((name, c, os.path.basename(src)))

    with open(os.path.join(OUT, "ground_truth.csv"), "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(["file", "class", "source"])
        w.writerows(rows)
    print("samples:", len(rows), "->", OUT)
    for c in CLASSES:
        print(" ", c, sum(1 for r in rows if r[1] == c))


if __name__ == "__main__":
    main()
