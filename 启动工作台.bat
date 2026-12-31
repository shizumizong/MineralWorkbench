@echo off
chcp 936 >nul
cd /d "%~dp0"
rem 双击启动矿物识别工作台：训练监控 / 实时推理 / 模型量化 / 量化推理 / 数据中心
rem 也可以把图片拖到这个 bat 上，直接加载那张图
if exist "%~dp0.venv\Scripts\python.exe" (
    "%~dp0.venv\Scripts\python.exe" "scripts\launch_qtapp.py" %*
) else (
    python "scripts\launch_qtapp.py" %*
)
if errorlevel 1 pause
