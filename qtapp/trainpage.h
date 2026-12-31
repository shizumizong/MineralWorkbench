// 训练监控页：启动 qt_train.py，实时刷新 loss / 准确率曲线
#pragma once

#include <QJsonObject>
#include <QWidget>

class LogView;
class MetricChart;
class PyWorker;
class QComboBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;

class TrainPage : public QWidget
{
    Q_OBJECT
public:
    explicit TrainPage(QWidget *parent = nullptr);

    void configure(const QString &python, const QString &projectRoot);

signals:
    void statusMessage(const QString &message);
    /// 训练任务开始 / 结束（供主窗口写入数据库与操作日志）
    void trainingStarted(const QString &name, const QString &model, int epochs,
                         int batch, int imgsz, const QString &device);
    void trainingFinished(const QString &name, const QString &bestPath,
                          double top1, const QString &status);

private slots:
    void startTraining();
    void stopTraining();

private:
    void handleEvent(const QJsonObject &obj);
    void setRunning(bool running);

    PyWorker *m_worker = nullptr;
    MetricChart *m_lossChart = nullptr;
    MetricChart *m_accChart = nullptr;
    LogView *m_log = nullptr;

    QLineEdit *m_model = nullptr;
    QLineEdit *m_name = nullptr;
    QSpinBox *m_epochs = nullptr;
    QSpinBox *m_batch = nullptr;
    QSpinBox *m_imgsz = nullptr;
    QComboBox *m_device = nullptr;

    QPushButton *m_start = nullptr;
    QPushButton *m_stop = nullptr;
    QProgressBar *m_progress = nullptr;
    QLabel *m_badge = nullptr;

    QString m_python;
    QString m_root;
    int m_totalEpochs = 0;
    bool m_running = false;
    bool m_finishedEmitted = true;
    QString m_lastBest;
    double m_lastTop1 = -1.0;
};
