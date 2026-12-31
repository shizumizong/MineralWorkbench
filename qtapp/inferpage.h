// 推理页：选图/拖图 -> 常驻服务推理 -> 实时展示 Top-5 概率
#pragma once

#include <QJsonObject>
#include <QString>
#include <QVector>
#include <QWidget>

class ServiceHub;
class ResultBars;
class QLabel;
class QPushButton;
class QSplitter;

class InferPage : public QWidget
{
    Q_OBJECT
public:
    explicit InferPage(ServiceHub *hub, QWidget *parent = nullptr);

    /// slots: (backend 关键字, 显示名称)，如 ("int8", "INT8 量化模型")
    void setSlots(const QVector<QPair<QString, QString>> &slotList);
    void setHeader(const QString &title, const QString &description);
    /// 外部（命令行参数）直接打开一张图
    void openImage(const QString &path) { handleFile(path); }

signals:
    void statusMessage(const QString &message);
    /// 单次推理成功后发出，主窗口据此写入 infer_record 表
    void inferenceLogged(const QString &image, const QString &backend,
                         const QString &cls, double prob, double ms);

private slots:
    void chooseImage();
    /// 对当前图片重新跑一遍（F5），用于观察耗时是否稳定
    void rerun();

private:
    struct Slot {
        QString backend;
        QString name;
        QLabel *info = nullptr;
        ResultBars *bars = nullptr;
        double ms = -1.0;   // 本次推理耗时，<0 表示还没有结果
        QString top1;       // 第一名类别，用来判断两个后端结论是否一致
        double p1 = 0.0;
    };

    void handleFile(const QString &path);
    void predict(const QString &path);
    void applyResult(int slotIndex, const QJsonObject &obj);
    /// 两个后端都有结果后，在底部汇总"提速倍数 + 结论是否一致"
    void updateSummary();

    ServiceHub *m_hub = nullptr;
    QWidget *m_slotHost = nullptr;
    QLabel *m_title = nullptr;
    QLabel *m_desc = nullptr;
    QLabel *m_preview = nullptr;
    QLabel *m_fileLabel = nullptr;
    QPushButton *m_choose = nullptr;
    QPushButton *m_rerun = nullptr;
    QLabel *m_summary = nullptr;
    QVector<Slot> m_slots;
    QString m_current;
    int m_generation = 0;
};
