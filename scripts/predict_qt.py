# -*- coding: utf-8 -*-
"""
YOLO26 矿物识别 —— PyQt5 版本（Qt 界面）

由原 predict.py（tkinter 版）改写而来，推理逻辑完全一致，界面换成 Qt。
新增：支持把图片直接拖进窗口。

用法：
    D:\\Anaconda\\envs\\labelme\\python.exe predict_qt.py
    D:\\Anaconda\\envs\\labelme\\python.exe predict_qt.py --weights runs\\mineral_yolo26n_cls\\weights\\best.pt

依赖：PyQt5 + ultralytics（labelme 环境里都已具备）
"""
import argparse
import glob
import os
import sys

from PyQt5.QtCore import Qt
from PyQt5.QtGui import QFont, QPixmap
from PyQt5.QtWidgets import (
    QApplication, QFileDialog, QFrame, QHBoxLayout, QLabel,
    QMainWindow, QMessageBox, QPushButton, QVBoxLayout, QWidget,
)

from ultralytics import YOLO

IMG_EXTS = (".jpg", ".jpeg", ".png", ".bmp", ".webp")


def find_best_pt():
    """自动查找最新的 best.pt 权重。"""
    base = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    candidates = glob.glob(os.path.join(base, "runs", "**", "best.pt"), recursive=True)
    if not candidates:
        return None
    return max(candidates, key=os.path.getmtime)


class ImageDropLabel(QLabel):
    """支持拖拽图片的预览标签。"""

    def __init__(self, on_drop, parent=None):
        super().__init__(parent)
        self._on_drop = on_drop
        self.setAcceptDrops(True)
        self.setAlignment(Qt.AlignCenter)
        self.setMinimumSize(560, 380)
        self.setFrameShape(QFrame.Box)
        self.setFrameShadow(QFrame.Sunken)
        self.setStyleSheet(
            "background:#ffffff; border:2px groove #c8c8c8; color:#999; font-size:15px;"
        )
        self.setText("暂无图片\n\n（拖入图片，或双击此处选择）")

    def dragEnterEvent(self, e):
        if e.mimeData().hasUrls():
            e.acceptProposedAction()

    def dropEvent(self, e):
        for url in e.mimeData().urls():
            path = url.toLocalFile()
            if path.lower().endswith(IMG_EXTS):
                self._on_drop(path)
                break

    def mouseDoubleClickEvent(self, e):
        self._on_drop(None)  # None 表示请求打开文件对话框


class MinerWindow(QMainWindow):
    def __init__(self, model, top_k=3):
        super().__init__()
        self.model = model
        self.top_k = top_k
        self.current_path = None

        self.setWindowTitle("矿物识别 · YOLO26")
        self.resize(760, 700)

        central = QWidget()
        self.setCentralWidget(central)
        root = QVBoxLayout(central)
        root.setContentsMargins(20, 16, 20, 16)
        root.setSpacing(12)

        # 顶部提示
        tip = QLabel("拖入图片 / 双击预览区 / 点击下方按钮，即可识别矿物种类")
        tip.setAlignment(Qt.AlignCenter)
        tip.setStyleSheet("color:#444; font-size:13px;")
        root.addWidget(tip)

        # 图片预览区
        self.preview = ImageDropLabel(self.handle_drop)
        root.addWidget(self.preview, stretch=1)

        # 结果区
        self.result = QLabel(f"模型已就绪，共 {len(model.names)} 类：\n"
                             + "、".join(model.names.values()))
        self.result.setAlignment(Qt.AlignLeft | Qt.AlignTop)
        self.result.setWordWrap(True)
        self.result.setMinimumHeight(110)
        self.result.setStyleSheet(
            "background:#fafafa; border:1px solid #e0e0e0; padding:10px;"
            "color:#c0392b; font-size:14px;"
        )
        root.addWidget(self.result)

        # 按钮区
        btn_row = QHBoxLayout()
        btn_row.addStretch()
        self.btn_open = QPushButton("选择图片")
        self.btn_clear = QPushButton("清空")
        for b in (self.btn_open, self.btn_clear):
            b.setMinimumWidth(120)
            b.setMinimumHeight(34)
            b.setStyleSheet("font-size:13px;")
        self.btn_open.clicked.connect(self.choose_file)
        self.btn_clear.clicked.connect(self.clear_all)
        btn_row.addWidget(self.btn_open)
        btn_row.addWidget(self.btn_clear)
        btn_row.addStretch()
        root.addLayout(btn_row)

        self.statusBar().showMessage("就绪")

    # ---------- 交互 ----------
    def handle_drop(self, path):
        if path is None:
            self.choose_file()
        else:
            self.predict(path)

    def choose_file(self):
        path, _ = QFileDialog.getOpenFileName(
            self, "选择矿物图片", "",
            "图片文件 (*.jpg *.jpeg *.png *.bmp *.webp);;所有文件 (*.*)",
        )
        if path:
            self.predict(path)

    def clear_all(self):
        self.current_path = None
        self.preview.setPixmap(QPixmap())
        self.preview.setText("暂无图片\n\n（拖入图片，或双击此处选择）")
        self.result.setText(f"模型已就绪，共 {len(self.model.names)} 类：\n"
                            + "、".join(self.model.names.values()))
        self.statusBar().showMessage("已清空")

    def predict(self, path):
        if not os.path.isfile(path):
            QMessageBox.warning(self, "错误", "文件不存在")
            return
        if not path.lower().endswith(IMG_EXTS):
            QMessageBox.warning(self, "错误", "不支持的文件格式，请选择图片文件")
            return

        # 预览
        pix = QPixmap(path)
        if pix.isNull():
            QMessageBox.warning(self, "错误", "图片加载失败")
            return
        self.current_path = path
        self.preview.setPixmap(pix.scaled(
            self.preview.size(), Qt.KeepAspectRatio, Qt.SmoothTransformation))
        self.preview.setText("")

        # 推理
        self.result.setText("预测中...")
        self.statusBar().showMessage("正在推理...")
        QApplication.processEvents()
        try:
            results = self.model.predict(source=path, device=0, verbose=False)
            r = results[0]
            data = r.probs.data
            k = min(self.top_k, data.shape[0])
            vals, ids = data.topk(k)
        except Exception as e:
            self.result.setText(f"预测失败：{e}")
            self.statusBar().showMessage("推理失败")
            return

        # 展示
        lines = [f"文件：{os.path.basename(path)}", f"识别结果（Top-{k}）："]
        for cid, val in zip(ids.tolist(), vals.tolist()):
            lines.append(f"    {self.model.names[int(cid)]:<14s}  {val:.2%}")
        self.result.setText("\n".join(lines))
        self.statusBar().showMessage("完成")

    def resizeEvent(self, e):
        super().resizeEvent(e)
        if self.current_path and self.preview.pixmap():
            pix = QPixmap(self.current_path)
            if not pix.isNull():
                self.preview.setPixmap(pix.scaled(
                    self.preview.size(), Qt.KeepAspectRatio, Qt.SmoothTransformation))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--weights", default=None, help="best.pt 权重路径（默认自动查找）")
    parser.add_argument("--top", type=int, default=3, help="显示前 k 个预测类别")
    args = parser.parse_args()

    weights = args.weights or find_best_pt()
    if not weights or not os.path.isfile(weights):
        print("[ERROR] 未找到权重文件，请用 --weights 指定 best.pt 路径")
        sys.exit(1)

    weights = os.path.abspath(weights)
    print(f"加载模型: {weights}")
    model = YOLO(weights)
    print(f"类别数: {len(model.names)}，类别: {list(model.names.values())}")

    app = QApplication(sys.argv)
    app.setFont(QFont("Microsoft YaHei", 10))
    win = MinerWindow(model, top_k=args.top)
    win.show()
    sys.exit(app.exec_())


if __name__ == "__main__":
    main()
