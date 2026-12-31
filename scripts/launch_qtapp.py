# -*- coding: utf-8 -*-
"""在 Qt Creator / PyCharm 里“运行”这个文件，就会弹出矿物识别工作台。

工作台本身是 Qt C++ 程序（qtapp/MineralWorkbench.exe），不是 Python 界面；
这个脚本只是一个启动器，让习惯按 Ctrl+R 的人不用去双击 exe。

它做了四件事：
  1. 自动定位 exe（优先 qtapp/release，其次 qtapp/build/release）
  2. exe 旁边没有 Qt 的 DLL 时，自动把 Qt 的 bin 目录塞进 PATH
  3. 命令行带的图片路径原样透传给工作台（会同时加载到两个推理页）
  4. 阻塞等待窗口关闭，这样 Qt Creator 的“运行中”状态才是对的

用法：
    python scripts/launch_qtapp.py
    python scripts/launch_qtapp.py "D:/某张矿物图.jpg"
"""
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

EXE_CANDIDATES = [
    os.path.join(ROOT, "qtapp", "release", "MineralWorkbench.exe"),
    os.path.join(ROOT, "qtapp", "build", "release", "MineralWorkbench.exe"),
]

QT_BIN_CANDIDATES = [
    r"E:\qt_1\6.8.2\mingw_64\bin",
    r"C:\Qt\6.8.2\mingw_64\bin",
]


def find_exe():
    for path in EXE_CANDIDATES:
        if os.path.isfile(path):
            return path
    return None


def build_hint():
    return (
        "先编译一次工作台：\n"
        "    cd qtapp\\build\n"
        "    qmake ../MineralWorkbench.pro -spec win32-g++ CONFIG+=release\n"
        "    mingw32-make -j8\n"
        "    copy build\\release\\MineralWorkbench.exe qtapp\\release\\"
    )


def main():
    exe = find_exe()
    if not exe:
        print("[错误] 找不到 MineralWorkbench.exe")
        print(build_hint())
        return 1

    env = os.environ.copy()
    # 没跑过 windeployqt 时，exe 旁边缺 Qt6Widgets.dll，只能靠 PATH 找
    if not os.path.isfile(os.path.join(os.path.dirname(exe), "Qt6Widgets.dll")):
        for d in QT_BIN_CANDIDATES:
            if os.path.isdir(d):
                env["PATH"] = d + os.pathsep + env.get("PATH", "")
                break

    cmd = [exe]
    for arg in sys.argv[1:]:
        # 相对路径按工程根解析，避免"按 exe 所在目录"算错
        if not os.path.isabs(arg) and os.path.exists(os.path.join(ROOT, arg)):
            arg = os.path.abspath(os.path.join(ROOT, arg))
        cmd.append(arg)

    print("[启动] %s" % exe)
    if len(cmd) > 1:
        print("[图片] %s" % cmd[1])
    print("[目录] %s" % ROOT)

    try:
        # cwd 用工程根目录：工作台里所有相对路径（runs/models/datasets）都按它算
        proc = subprocess.Popen(cmd, cwd=ROOT, env=env)
    except OSError as e:
        print("[错误] 启动失败：%s: %s" % (type(e).__name__, e))
        return 1

    print("[PID ] %d  —— 关闭工作台窗口后本脚本自动结束" % proc.pid)
    code = proc.wait()
    print("[退出] code=%d" % code)
    return 0


if __name__ == "__main__":
    sys.exit(main())
