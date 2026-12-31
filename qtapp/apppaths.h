// 工程路径探测：定位包含 scripts/ 的工程根目录与可用的 Python 解释器
#pragma once

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QString>
#include <QStringList>

namespace AppPaths {

inline QString projectRoot()
{
    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 8; ++i) {
        if (QFileInfo::exists(dir.filePath(QStringLiteral("scripts/qt_train.py")))
            && QFileInfo::exists(dir.filePath(QStringLiteral("scripts/qt_service.py"))))
            return dir.absolutePath();
        if (!dir.cdUp())
            break;
    }
    dir = QDir::current();
    for (int i = 0; i < 8; ++i) {
        if (QFileInfo::exists(dir.filePath(QStringLiteral("scripts/qt_train.py"))))
            return dir.absolutePath();
        if (!dir.cdUp())
            break;
    }
    return QDir::currentPath();
}

/// 优先使用工程内 .venv（由 Anaconda 环境复用而来），其次 Anaconda 环境
inline QString defaultPython(const QString &root)
{
    const QStringList candidates{
        QDir(root).filePath(QStringLiteral(".venv/Scripts/python.exe")),
        QStringLiteral("D:/Anaconda/envs/labelme/python.exe"),
        QStringLiteral("D:/Anaconda/envs/yolo26/python.exe")};
    for (const QString &c : candidates) {
        if (QFileInfo::exists(c))
            return QDir::toNativeSeparators(c);
    }
    return QStringLiteral("python");
}

} // namespace AppPaths
