// 模型量化页：导出 ONNX + INT8 静态量化，显示体积/精度/速度对比
#pragma once

#include <QJsonObject>
#include <QWidget>

class LogView;
class PyWorker;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QTableWidget;

class QuantPage : public QWidget
{
    Q_OBJECT
public:
    explicit QuantPage(QWidget *parent = nullptr);

    void configure(const QString &python, const QString &projectRoot);
    void setDefaultPt(const QString &ptPath);

signals:
    void statusMessage(const QString &message);
    void quantized(const QString &fp32Path, const QString &int8Path);
    /// 量化完成后的完整报告（体积/精度/耗时），供主窗口写入 quant_record 表
    void quantReported(const QJsonObject &report);

private slots:
    void startQuantize();
    void openOutputDir();

private:
    void handleEvent(const QJsonObject &obj);
    void setRunning(bool running);
    /// 把一份量化报告（体积/精度/耗时）填进对比表
    void applyReport(const QJsonObject &obj, bool fromHistory);
    /// 启动时读 models/quant_report.json，恢复上次的量化结果
    void loadLastReport();

    PyWorker *m_worker = nullptr;
    QLineEdit *m_pt = nullptr;
    QLineEdit *m_out = nullptr;
    QSpinBox *m_calib = nullptr;
    QSpinBox *m_samples = nullptr;
    QPushButton *m_start = nullptr;
    QPushButton *m_open = nullptr;
    QProgressBar *m_progress = nullptr;
    QLabel *m_stage = nullptr;
    QLabel *m_summary = nullptr;
    QTableWidget *m_table = nullptr;
    LogView *m_log = nullptr;

    QString m_python;
    QString m_root;
    bool m_running = false;
};
