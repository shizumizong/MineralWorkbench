#include "resultbars.h"

#include "theme.h"

#include <QPainter>
#include <QtMath>

ResultBars::ResultBars(QWidget *parent)
    : QWidget(parent)
{
    setMinimumHeight(180);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void ResultBars::setItems(const QVector<QPair<QString, double>> &items)
{
    m_items = items;
    update();
}

void ResultBars::clearItems()
{
    m_items.clear();
    update();
}

void ResultBars::setPlaceholder(const QString &text)
{
    m_placeholder = text;
    update();
}

void ResultBars::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    p.setPen(Qt::NoPen);
    p.setBrush(Theme::Card);
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);

    if (m_items.isEmpty()) {
        p.setPen(Theme::TextFaint);
        p.setFont(Theme::uiFont(10));
        p.drawText(rect(), Qt::AlignCenter, m_placeholder);
        return;
    }

    const qreal left = 16, right = 16, top = 14;
    const qreal nameW = 92;
    const qreal pctW = 62;
    const int n = m_items.size();
    const qreal rowH = qMin<qreal>(40.0, (height() - top - 12) / qMax(n, 1));
    const qreal barH = qMin<qreal>(12.0, rowH * 0.42);

    for (int i = 0; i < n; ++i) {
        const QString name = m_items[i].first;
        const double prob = qBound(0.0, m_items[i].second, 1.0);
        const qreal y = top + i * rowH;
        const bool top1 = (i == 0);

        // 名称
        p.setPen(top1 ? Theme::Danger : Theme::Text);
        p.setFont(Theme::uiFont(10, top1));
        p.drawText(QRectF(left, y, nameW, rowH), Qt::AlignLeft | Qt::AlignVCenter, name);

        // 轨道
        const QRectF track(left + nameW, y + (rowH - barH) / 2,
                           width() - left - right - nameW - pctW - 8, barH);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0xEE, 0xF1, 0xF5));
        p.drawRoundedRect(track, barH / 2, barH / 2);

        // 填充
        QColor fill = top1 ? Theme::Danger : QColor(0x94, 0x9C, 0xA8);
        QRectF bar = track;
        bar.setWidth(qMax<qreal>(track.width() * prob, prob > 0 ? 3.0 : 0.0));
        p.setBrush(fill);
        p.drawRoundedRect(bar, barH / 2, barH / 2);

        // 百分比
        p.setPen(top1 ? Theme::Danger : Theme::TextDim);
        p.setFont(Theme::uiFont(10, top1));
        p.drawText(QRectF(width() - right - pctW, y, pctW, rowH),
                   Qt::AlignRight | Qt::AlignVCenter,
                   QStringLiteral("%1%").arg(prob * 100, 0, 'f', 2));
    }
}
