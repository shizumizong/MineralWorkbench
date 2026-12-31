#include "metricchart.h"

#include "theme.h"

#include <QPainter>
#include <QPainterPath>
#include <QtMath>

MetricChart::MetricChart(QWidget *parent)
    : QWidget(parent)
{
    setMinimumHeight(140);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void MetricChart::setTitle(const QString &title)
{
    m_title = title;
    update();
}

void MetricChart::addSeries(const QString &name, const QColor &color)
{
    m_series.append(Series{name, color, {}});
    update();
}

void MetricChart::appendValue(int seriesIndex, double value)
{
    if (seriesIndex < 0 || seriesIndex >= m_series.size())
        return;
    m_series[seriesIndex].points.append(value);
    update();
}

void MetricChart::reset()
{
    for (auto &s : m_series)
        s.points.clear();
    update();
}

void MetricChart::setFixedRange(double lo, double hi)
{
    m_fixedLo = lo;
    m_fixedHi = hi;
    update();
}

QRectF MetricChart::plotRect() const
{
    return QRectF(rect()).adjusted(52, 30, -14, -26);
}

void MetricChart::rangeFor(double &lo, double &hi) const
{
    if (m_fixedHi > m_fixedLo) {
        lo = m_fixedLo;
        hi = m_fixedHi;
        return;
    }
    bool any = false;
    lo = 1e9;
    hi = -1e9;
    for (const auto &s : m_series) {
        for (double v : s.points) {
            if (qIsNaN(v))
                continue;
            lo = qMin(lo, v);
            hi = qMax(hi, v);
            any = true;
        }
    }
    if (!any) {
        lo = 0.0;
        hi = 1.0;
        return;
    }
    if (qFuzzyCompare(lo, hi)) {
        lo -= 0.1;
        hi += 0.1;
    } else {
        const double pad = (hi - lo) * 0.18;
        lo -= pad;
        hi += pad;
    }
    if (lo > 0 && lo < hi * 0.35)
        lo = 0.0;
}

void MetricChart::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    const QRectF r = rect();
    p.setPen(Qt::NoPen);
    p.setBrush(Theme::Card);
    p.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);

    const QRectF pr = plotRect();
    double lo, hi;
    rangeFor(lo, hi);

    // 标题
    p.setPen(Theme::Text);
    p.setFont(Theme::uiFont(10, true));
    p.drawText(QRectF(r.left() + 14, r.top() + 6, r.width() - 28, 20),
               Qt::AlignLeft | Qt::AlignVCenter, m_title);

    // 图例
    qreal lx = r.right() - 14;
    p.setFont(Theme::uiFont(9));
    for (int i = m_series.size() - 1; i >= 0; --i) {
        const QString label = m_series[i].name;
        const int w = p.fontMetrics().horizontalAdvance(label);
        lx -= (w + 26);
        p.setPen(Qt::NoPen);
        p.setBrush(m_series[i].color);
        p.drawRoundedRect(QRectF(lx, r.top() + 10, 14, 3), 1.5, 1.5);
        p.setPen(Theme::TextDim);
        p.drawText(QRectF(lx + 18, r.top() + 3, w + 6, 18),
                   Qt::AlignLeft | Qt::AlignVCenter, label);
        lx -= 10;
    }

    // 网格 + Y 轴刻度
    p.setFont(Theme::uiFont(8));
    for (int i = 0; i <= 4; ++i) {
        const double t = i / 4.0;
        const qreal y = pr.bottom() - pr.height() * t;
        p.setPen(QPen(QColor(0xEE, 0xF1, 0xF5), 1));
        p.drawLine(QPointF(pr.left(), y), QPointF(pr.right(), y));
        const double v = lo + (hi - lo) * t;
        p.setPen(Theme::TextFaint);
        const QString txt = m_percent ? QStringLiteral("%1%").arg(v * 100, 0, 'f', 0)
                                      : QString::number(v, 'f', 2);
        p.drawText(QRectF(r.left() + 4, y - 9, 44, 18),
                   Qt::AlignRight | Qt::AlignVCenter, txt);
    }

    // X 轴刻度（epoch）
    int maxLen = 0;
    for (const auto &s : m_series)
        maxLen = qMax(maxLen, s.points.size());
    const int xMax = qMax(maxLen - 1, 4);
    p.setPen(Theme::TextFaint);
    for (int i = 0; i <= 4; ++i) {
        const double t = i / 4.0;
        const qreal x = pr.left() + pr.width() * t;
        const int ep = qRound(t * xMax) + 1;
        p.drawText(QRectF(x - 20, pr.bottom() + 4, 40, 18),
                   Qt::AlignHCenter | Qt::AlignVCenter, QStringLiteral("E%1").arg(ep));
    }

    if (maxLen == 0) {
        p.setPen(Theme::TextFaint);
        p.setFont(Theme::uiFont(10));
        p.drawText(pr, Qt::AlignCenter, QStringLiteral("暂无数据"));
        return;
    }

    // 曲线
    p.setClipRect(pr.adjusted(-1, -6, 1, 1));
    for (const auto &s : m_series) {
        const int n = s.points.size();
        if (n == 0)
            continue;
        auto toPoint = [&](int i) {
            const double x = n == 1 ? pr.left()
                                    : pr.left() + pr.width() * (double(i) / qMax(xMax, 1));
            const double v = s.points[i];
            const double y = pr.bottom() - pr.height() * ((v - lo) / (hi - lo));
            return QPointF(x, y);
        };

        QPainterPath path(toPoint(0));
        for (int i = 1; i < n; ++i)
            path.lineTo(toPoint(i));
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(s.color, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(path);

        // 面积填充
        if (n > 1) {
            QPainterPath area = path;
            area.lineTo(toPoint(n - 1).x(), pr.bottom());
            area.lineTo(toPoint(0).x(), pr.bottom());
            area.closeSubpath();
            QColor fill = s.color;
            fill.setAlpha(28);
            p.setPen(Qt::NoPen);
            p.setBrush(fill);
            p.drawPath(area);
        }

        // 末端点 + 数值
        const QPointF last = toPoint(n - 1);
        p.setPen(QPen(Theme::Card, 2));
        p.setBrush(s.color);
        p.drawEllipse(last, 3.6, 3.6);

        const double lv = s.points.last();
        const QString txt = m_percent ? QStringLiteral("%1%").arg(lv * 100, 0, 'f', 1)
                                      : QString::number(lv, 'f', 3);
        p.setPen(s.color);
        p.setFont(Theme::uiFont(8, true));
        const qreal tw = p.fontMetrics().horizontalAdvance(txt);
        p.drawText(QPointF(qMin(last.x() + 8, pr.right() - tw), qMax(last.y() - 8, pr.top() + 12)), txt);
    }
    p.setClipping(false);
}
