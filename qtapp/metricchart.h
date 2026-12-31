// 轻量实时曲线（QPainter 手绘，不依赖 Qt Charts）
#pragma once

#include <QColor>
#include <QString>
#include <QVector>
#include <QWidget>

class MetricChart : public QWidget
{
    Q_OBJECT
public:
    explicit MetricChart(QWidget *parent = nullptr);

    void setTitle(const QString &title);
    void addSeries(const QString &name, const QColor &color);
    void appendValue(int seriesIndex, double value);   // 每个 epoch 追加一个点
    void reset();
    /// 固定 Y 轴范围（如准确率 0~1）；lo >= hi 表示自动
    void setFixedRange(double lo, double hi);
    void setPercentAxis(bool on) { m_percent = on; }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    struct Series {
        QString name;
        QColor color;
        QVector<double> points;
    };

    QRectF plotRect() const;
    void rangeFor(double &lo, double &hi) const;

    QVector<Series> m_series;
    QString m_title;
    double m_fixedLo = 0.0;
    double m_fixedHi = 0.0;
    bool m_percent = false;
};
