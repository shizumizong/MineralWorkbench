// 推理结果的横向概率条
#pragma once

#include <QString>
#include <QVector>
#include <QWidget>

class ResultBars : public QWidget
{
    Q_OBJECT
public:
    explicit ResultBars(QWidget *parent = nullptr);

    void setItems(const QVector<QPair<QString, double>> &items);
    void clearItems();
    void setPlaceholder(const QString &text);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QVector<QPair<QString, double>> m_items;
    QString m_placeholder = QStringLiteral("尚未推理");
};
