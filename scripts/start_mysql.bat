@echo off
chcp 936 >nul
rem 启动本机 MySQL 8.0（3306）——矿物识别工作台与项目1共用工作区 MySQL 实例
netstat -ano | findstr ":3306" | findstr "LISTENING" >nul 2>&1
if not errorlevel 1 (
    echo MySQL 已在 3306 端口运行
    exit /b 0
)
set "MYSQL_HOME=E:/free/gongchenganli/kygl-system/tools"
if not exist "%MYSQL_HOME%\mysql-8.0.46-winx64\bin\mysqld.exe" (
    echo 未找到 MySQL 程序：%MYSQL_HOME%\mysql-8.0.46-winx64\bin\mysqld.exe
    echo 请先确认本机 MySQL 8.0 安装位置，或手动启动 3306 端口的 MySQL 服务。
    exit /b 1
)
start "MySQL 8.0 (3306)" /min "%MYSQL_HOME%\mysql-8.0.46-winx64\bin\mysqld.exe" --defaults-file="%MYSQL_HOME%\my.ini" --console
echo MySQL 启动中... 端口 3306，数据库 mineral_workbench
timeout /t 3 >nul
