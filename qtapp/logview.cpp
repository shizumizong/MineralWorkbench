#include "logview.h"

#include "theme.h"

#include <QScrollBar>
#include <QTextCursor>

LogView::LogView(QWidget *parent)
    : QPlainTextEdit(parent)
{
    setReadOnly(true);
    setMaximumBlockCount(8000);
    setFont(Theme::monoFont(9));
    setLineWrapMode(QPlainTextEdit::NoWrap);
    setFrameShape(QFrame::NoFrame);

    setStyleSheet(QStringLiteral(
        "QPlainTextEdit{background:#1B1F27;color:#D7DCE4;border:1px solid %1;"
        "border-radius:6px;padding:6px;selection-background-color:#334155;}")
        .arg(Theme::Border.name()));
}

void LogView::appendLine(const QString &text, const QString &level)
{
    QString color = QStringLiteral("#C6CBD4");
    if (level == QStringLiteral("ok"))
        color = QStringLiteral("#3DD68C");
    else if (level == QStringLiteral("warn"))
        color = QStringLiteral("#E8B339");
    else if (level == QStringLiteral("error"))
        color = QStringLiteral("#F26D6D");
    else if (level == QStringLiteral("stage"))
        color = QStringLiteral("#6FA8FF");

    QString safe = text.toHtmlEscaped();
    appendHtml(QStringLiteral("<span style=\"color:%1;white-space:pre;\">%2</span>")
                   .arg(color, safe));
    verticalScrollBar()->setValue(verticalScrollBar()->maximum());
}
