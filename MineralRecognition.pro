#-------------------------------------------------
#
#  矿物识别 · YOLO26  （Qt Creator 工程文件）
#
#  用途：让 Qt Creator 以"项目"形式打开这个文件夹，
#        在左侧工程树里直接浏览 / 编辑 / 搜索所有源码。
#
#  重要说明：
#   1. 这是一个 TEMPLATE = aux 的"文件清单"工程，只负责把文件挂到
#      Qt Creator 的工程树里，本身不编译任何东西。
#      按 Ctrl+B 不会有编译输出，这是正常的。
#   2. 按 Ctrl+R 运行的是 scripts/launch_qtapp.py，
#      它会拉起真正的桌面程序 qtapp/release/MineralWorkbench.exe。
#      （旧的独立预测界面 scripts/predict_qt.py 仍然保留，只是不再是默认入口）
#   3. 真正的 C++ 工作台是独立工程 qtapp/MineralWorkbench.pro，
#      要改界面代码时，用 Qt Creator 单独打开那个 .pro 再编译。
#
#-------------------------------------------------

TEMPLATE = aux
TARGET   = MineralRecognition

# ---- Python 源码 ----
#   launch_qtapp.py  启动器（Ctrl+R 的入口）
#   qt_service.py    常驻推理服务（被工作台以子进程方式拉起）
#   qt_train.py      训练监控用的输出脚本
#   qt_quantize.py   ONNX 导出 + INT8 量化
PYTHON_SOURCES = \
    scripts/launch_qtapp.py \
    scripts/qt_service.py \
    scripts/qt_train.py \
    scripts/qt_quantize.py \
    scripts/predict_qt.py \
    scripts/predict.py \
    scripts/train.py \
    scripts/validate.py \
    scripts/split_dataset.py

OTHER_FILES += $$PYTHON_SOURCES

# ---- 桌面工作台的 C++ 源码（只列出来方便查看，编译要打开 qtapp/MineralWorkbench.pro）----
QTAPP_SOURCES = \
    qtapp/MineralWorkbench.pro \
    qtapp/main.cpp \
    qtapp/mainwindow.h qtapp/mainwindow.cpp \
    qtapp/trainpage.h qtapp/trainpage.cpp \
    qtapp/inferpage.h qtapp/inferpage.cpp \
    qtapp/quantpage.h qtapp/quantpage.cpp \
    qtapp/pyworker.h qtapp/pyworker.cpp \
    qtapp/servicehub.h qtapp/servicehub.cpp \
    qtapp/metricchart.h qtapp/metricchart.cpp \
    qtapp/resultbars.h qtapp/resultbars.cpp \
    qtapp/logview.h qtapp/logview.cpp \
    qtapp/theme.h

OTHER_FILES += $$QTAPP_SOURCES

# ---- 启动脚本与数据清单 ----
OTHER_FILES += \
    启动矿物识别.bat \
    启动工作台.bat \
    datasets/class_names.txt

DISTFILES += \
    MineralRecognition.pro
