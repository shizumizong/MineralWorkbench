QT += core gui widgets sql

CONFIG += c++17
CONFIG -= console

TARGET   = MineralWorkbench
TEMPLATE = app

# 中文界面 + UTF-8 源码（MinGW 下强制 UTF-8 执行字符集）
QMAKE_CXXFLAGS += -finput-charset=UTF-8 -fexec-charset=UTF-8

INCLUDEPATH += $$PWD

HEADERS += \
    theme.h \
    apppaths.h \
    database.h \
    pyworker.h \
    servicehub.h \
    logview.h \
    metricchart.h \
    resultbars.h \
    trainpage.h \
    inferpage.h \
    quantpage.h \
    labelpage.h \
    recordspage.h \
    logindialog.h \
    mainwindow.h

SOURCES += \
    main.cpp \
    database.cpp \
    pyworker.cpp \
    servicehub.cpp \
    logview.cpp \
    metricchart.cpp \
    resultbars.cpp \
    trainpage.cpp \
    inferpage.cpp \
    quantpage.cpp \
    labelpage.cpp \
    recordspage.cpp \
    logindialog.cpp \
    mainwindow.cpp
