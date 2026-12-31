// 带颜色等级的日志面板
#pragma once

#include <QPlainTextEdit>

class LogView : public QPlainTextEdit
{
    Q_OBJECT
public:
    explicit LogView(QWidget *parent = nullptr);

    void appendInfo(const QString &text) { appendLine(text, QStringLiteral("info")); }
    void appendOk(const QString &text) { appendLine(text, QStringLiteral("ok")); }
    void appendWarn(const QString &text) { appendLine(text, QStringLiteral("warn")); }
    void appendError(const QString &text) { appendLine(text, QStringLiteral("error")); }
    void appendLine(const QString &text, const QString &level = QStringLiteral("info"));
};
