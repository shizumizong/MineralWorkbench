#include "trainpage.h"

#include "logview.h"
#include "metricchart.h"
#include "pyworker.h"
#include "theme.h"

#include <QComboBox>
#include <QDir>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonValue>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace {
QLabel *caption(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    l->setStyleSheet(QStringLiteral("color:%1;font-size:12px;").arg(Theme::TextDim.name()));
    return l;
}
} // namespace

TrainPage::TrainPage(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(12);

    // ---------- 说明 ----------
    auto *head = new QVBoxLayout;
    head->setSpacing(2);
    auto *title = new QLabel(QStringLiteral("训练监控"), this);
    title->setFont(Theme::uiFont(15, true));
    auto *sub = caption(QStringLiteral(
        "拉起 qt_train.py 开始训练，每个 epoch 结束后把指标回传给界面实时绘图；停止按钮会结束 Python 进程。"), this);
    sub->setWordWrap(true);
    head->addWidget(title);
    head->addWidget(sub);
    root->addLayout(head);

    // ---------- 参数卡片 ----------
    auto *card = new QFrame(this);
    card->setObjectName(QStringLiteral("card"));
    auto *grid = new QGridLayout(card);
    grid->setContentsMargins(14, 12, 14, 12);
    grid->setHorizontalSpacing(14);
    grid->setVerticalSpacing(6);

    m_model = new QLineEdit(QStringLiteral("yolo26-cls.yaml"), card);
    m_model->setToolTip(QStringLiteral("yolo26-cls.yaml 从头训练；也可填 yolo26n-cls.pt 用预训练权重"));

    m_epochs = new QSpinBox(card);
    m_epochs->setRange(1, 500);
    m_epochs->setValue(10);

    m_batch = new QSpinBox(card);
    m_batch->setRange(1, 256);
    m_batch->setValue(32);

    m_imgsz = new QSpinBox(card);
    m_imgsz->setRange(96, 640);
    m_imgsz->setSingleStep(32);
    m_imgsz->setValue(224);

    m_device = new QComboBox(card);
    m_device->addItem(QStringLiteral("GPU 0"), QStringLiteral("0"));
    m_device->addItem(QStringLiteral("CPU"), QStringLiteral("cpu"));

    m_name = new QLineEdit(QStringLiteral("mineral_qt"), card);

    const QStringList names{QStringLiteral("模型"), QStringLiteral("轮数"), QStringLiteral("批大小"),
                            QStringLiteral("输入尺寸"), QStringLiteral("设备"), QStringLiteral("输出名称")};
    QWidget *widgets[] = {m_model, m_epochs, m_batch, m_imgsz, m_device, m_name};
    for (int i = 0; i < names.size(); ++i) {
        grid->addWidget(caption(names[i], card), 0, i);
        grid->addWidget(widgets[i], 1, i);
    }
    grid->setColumnStretch(0, 2);
    grid->setColumnStretch(5, 2);

    m_start = new QPushButton(QStringLiteral("开始训练"), card);
    m_start->setObjectName(QStringLiteral("primary"));
    m_start->setMinimumWidth(112);
    m_start->setMinimumHeight(34);
    m_stop = new QPushButton(QStringLiteral("停止"), card);
    m_stop->setMinimumWidth(80);
    m_stop->setMinimumHeight(34);
    m_stop->setEnabled(false);
    grid->addWidget(m_start, 0, 6, 2, 1);
    grid->addWidget(m_stop, 0, 7, 2, 1);
    root->addWidget(card);

    // ---------- 曲线 ----------
    auto *charts = new QHBoxLayout;
    charts->setSpacing(12);
    m_lossChart = new MetricChart(this);
    m_lossChart->setTitle(QStringLiteral("训练损失 loss"));
    m_lossChart->addSeries(QStringLiteral("loss"), Theme::Series1);
    m_accChart = new MetricChart(this);
    m_accChart->setTitle(QStringLiteral("验证集 Top-1 准确率"));
    m_accChart->addSeries(QStringLiteral("top1"), Theme::Series2);
    m_accChart->setFixedRange(0.0, 1.0);
    m_accChart->setPercentAxis(true);
    charts->addWidget(m_lossChart, 1);
    charts->addWidget(m_accChart, 1);
    root->addLayout(charts, 1);

    // ---------- 进度 ----------
    auto *progRow = new QHBoxLayout;
    m_progress = new QProgressBar(this);
    m_progress->setRange(0, 10);
    m_progress->setValue(0);
    m_progress->setTextVisible(true);
    m_progress->setFormat(QStringLiteral("%v / %m epoch"));
    m_badge = caption(QStringLiteral("就绪"), this);
    progRow->addWidget(m_progress, 1);
    progRow->addWidget(m_badge);
    root->addLayout(progRow);

    // ---------- 日志 ----------
    m_log = new LogView(this);
    m_log->setMinimumHeight(150);
    root->addWidget(m_log, 1);

    // ---------- 进程 ----------
    m_worker = new PyWorker(this);
    connect(m_worker, &PyWorker::logLine, this, [this](const QString &line) {
        m_log->appendLine(line);
    });
    connect(m_worker, &PyWorker::jsonEvent, this, &TrainPage::handleEvent);
    connect(m_worker, &PyWorker::failed, this, [this](const QString &msg) {
        m_log->appendError(msg);
        setRunning(false);
    });
    connect(m_worker, &PyWorker::finished, this, [this](int code) {
        setRunning(false);
        const QString status = (code == 0 && !m_lastBest.isEmpty()) ? QStringLiteral("已完成")
                               : (m_finishedEmitted ? QStringLiteral("已停止")
                                                    : QStringLiteral("失败"));
        m_badge->setText(code == 0 ? QStringLiteral("训练结束") : QStringLiteral("进程退出（code %1）").arg(code));
        if (!m_finishedEmitted) {
            m_finishedEmitted = true;
            emit trainingFinished(m_name->text().trimmed(), m_lastBest, m_lastTop1, status);
        }
        emit statusMessage(QStringLiteral("训练进程已结束"));
    });

    connect(m_start, &QPushButton::clicked, this, &TrainPage::startTraining);
    connect(m_stop, &QPushButton::clicked, this, &TrainPage::stopTraining);
}

void TrainPage::configure(const QString &python, const QString &projectRoot)
{
    m_python = python;
    m_root = projectRoot;
}

void TrainPage::setRunning(bool running)
{
    m_running = running;
    m_start->setEnabled(!running);
    m_stop->setEnabled(running);
    m_start->setText(running ? QStringLiteral("训练中…") : QStringLiteral("开始训练"));
}

void TrainPage::startTraining()
{
    if (m_running)
        return;
    if (m_python.isEmpty() || m_root.isEmpty()) {
        m_log->appendError(QStringLiteral("请先在顶部设置 Python 解释器与工程目录"));
        return;
    }

    m_log->clear();
    m_lossChart->reset();
    m_accChart->reset();
    m_totalEpochs = m_epochs->value();
    m_finishedEmitted = false;
    m_lastBest.clear();
    m_lastTop1 = -1.0;
    m_progress->setRange(0, m_totalEpochs);
    m_progress->setValue(0);
    m_badge->setText(QStringLiteral("启动中…"));

    m_worker->setProgram(m_python);
    m_worker->setWorkingDir(m_root);

    emit trainingStarted(m_name->text().trimmed(), m_model->text().trimmed(), m_totalEpochs,
                         m_batch->value(), m_imgsz->value(), m_device->currentText());

    const QStringList args{
        QStringLiteral("scripts/qt_train.py"),
        QStringLiteral("--model"), m_model->text().trimmed(),
        QStringLiteral("--epochs"), QString::number(m_totalEpochs),
        QStringLiteral("--batch"), QString::number(m_batch->value()),
        QStringLiteral("--imgsz"), QString::number(m_imgsz->value()),
        QStringLiteral("--device"), m_device->currentData().toString(),
        QStringLiteral("--name"), m_name->text().trimmed()};

    if (!m_worker->start(args)) {
        m_badge->setText(QStringLiteral("启动失败"));
        return;
    }
    setRunning(true);
    emit statusMessage(QStringLiteral("训练已启动"));
}

void TrainPage::stopTraining()
{
    if (!m_running)
        return;
    m_log->appendWarn(QStringLiteral("正在停止训练进程…"));
    m_worker->stop(4000);
    setRunning(false);
    m_badge->setText(QStringLiteral("已停止"));
}

void TrainPage::handleEvent(const QJsonObject &obj)
{
    const QString type = obj.value(QStringLiteral("t")).toString();

    if (type == QStringLiteral("start")) {
        m_totalEpochs = obj.value(QStringLiteral("epochs")).toInt(m_totalEpochs);
        m_progress->setRange(0, m_totalEpochs);
        m_log->appendLine(QStringLiteral("[事件] 开始训练 %1，共 %2 轮，设备 %3")
                              .arg(obj.value(QStringLiteral("model")).toString())
                              .arg(m_totalEpochs)
                              .arg(obj.value(QStringLiteral("device")).toString()),
                          QStringLiteral("stage"));
        return;
    }

    if (type == QStringLiteral("epoch")) {
        const int e = obj.value(QStringLiteral("e")).toInt();
        const double loss = obj.value(QStringLiteral("loss")).toDouble();
        const QJsonValue top1v = obj.value(QStringLiteral("top1"));
        const bool hasTop1 = top1v.isDouble();

        m_lossChart->appendValue(0, loss);
        if (hasTop1)
            m_accChart->appendValue(0, top1v.toDouble());

        m_progress->setValue(e);
        m_badge->setText(hasTop1
                             ? QStringLiteral("Epoch %1/%2   loss %3   top1 %4%")
                                   .arg(e).arg(m_totalEpochs)
                                   .arg(loss, 0, 'f', 4)
                                   .arg(top1v.toDouble() * 100, 0, 'f', 2)
                             : QStringLiteral("Epoch %1/%2   loss %3")
                                   .arg(e).arg(m_totalEpochs).arg(loss, 0, 'f', 4));
        return;
    }

    if (type == QStringLiteral("done")) {
        const QString best = obj.value(QStringLiteral("best")).toString();
        const double top1 = obj.value(QStringLiteral("top1")).toDouble();
        m_log->appendOk(QStringLiteral("训练完成，最佳权重：%1（Top-1 %2%）")
                            .arg(QDir::toNativeSeparators(best))
                            .arg(top1 * 100, 0, 'f', 2));
        m_badge->setText(QStringLiteral("训练完成"));
        m_progress->setValue(m_progress->maximum());
        m_lastBest = best;
        m_lastTop1 = top1;
        if (!m_finishedEmitted) {
            m_finishedEmitted = true;
            emit trainingFinished(m_name->text().trimmed(), best, top1, QStringLiteral("已完成"));
        }
        return;
    }

    if (type == QStringLiteral("error")) {
        m_log->appendError(obj.value(QStringLiteral("msg")).toString());
        m_badge->setText(QStringLiteral("出错"));
        setRunning(false);
        if (!m_finishedEmitted) {
            m_finishedEmitted = true;
            emit trainingFinished(m_name->text().trimmed(), QString(), -1.0, QStringLiteral("失败"));
        }
    }
}
