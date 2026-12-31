@echo off
chcp 936 >nul
cd /d "%~dp0"
if exist "%~dp0.venv\Scripts\python.exe" (
    "%~dp0.venv\Scripts\python.exe" "scripts\predict_qt.py" %*
) else (
    python "scripts\predict_qt.py" %*
)
if errorlevel 1 pause
