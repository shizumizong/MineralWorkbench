#include "quantpage.h"

#include "logview.h"
#include "pyworker.h"
#include "theme.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace {
QLabel *caption(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    l->setStyleSheet(QStringLiteral("color:%1;font-size:12px;").arg(Theme::TextDim.name()));
    return l;
}

QTableWidgetItem *cell(const QString &text, bool strong = false)
{
    auto *it = new QTableWidgetItem(text);
    it->setTextAlignment(Qt::AlignCenter);
    if (strong) {
        QFont f = Theme::uiFont(10, true);
        it->setFont(f);
    }
    return it;
}
} // namespace

QuantPage::QuantPage(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(12);

    auto *title = new QLabel(QStringLiteral("模型量化"), this);
    title->setFont(Theme::uiFont(15, true));
    auto *desc = caption(QStringLiteral(
        "把 best.pt 导出为 ONNX，再用验证集做校准，执行 INT8 静态量化（QDQ / per-channel）。"
        "完成后自动对比体积、准确率与单张耗时。"), this);
    desc->setWordWrap(true);
    root->addWidget(title);
    root->addWidget(desc);

    // ---------- 参数 ----------
    auto *card = new QFrame(this);
    card->setObjectName(QStringLiteral("card"));
    auto *grid = new QGridLayout(card);
    grid->setContentsMargins(14, 12, 14, 12);
    grid->setHorizontalSpacing(14);
    grid->setVerticalSpacing(6);

    m_pt = new QLineEdit(card);
    m_pt->setPlaceholderText(QStringLiteral("runs/.../weights/best.pt"));
    m_calib = new QSpinBox(card);
    m_calib->setRange(8, 1000);
    m_calib->setValue(64);
    m_samples = new QSpinBox(card);
    m_samples->setRange(10, 2000);
    m_samples->setValue(60);
    m_out = new QLineEdit(card);
    m_out->setText(QStringLiteral("models"));

    grid->addWidget(caption(QStringLiteral("PyTorch 权重"), card), 0, 0);
    grid->addWidget(m_pt, 1, 0);
    grid->addWidget(caption(QStringLiteral("校准图片数"), card), 0, 1);
    grid->addWidget(m_calib, 1, 1);
    grid->addWidget(caption(QStringLiteral("精度对比张数"), card), 0, 2);
    grid->addWidget(m_samples, 1, 2);
    grid->addWidget(caption(QStringLiteral("输出目录"), card), 0, 3);
    grid->addWidget(m_out, 1, 3);
    grid->setColumnStretch(0, 3);
    grid->setColumnStretch(3, 2);

    m_start = new QPushButton(QStringLiteral("开始量化"), card);
    m_start->setObjectName(QStringLiteral("primary"));
    m_start->setMinimumHeight(34);
    m_start->setMinimumWidth(110);
    m_open = new QPushButton(QStringLiteral("打开输出目录"), card);
    m_open->setMinimumHeight(34);
    grid->addWidget(m_start, 0, 4, 2, 1);
    grid->addWidget(m_open, 0, 5, 2, 1);
    root->addWidget(card);

    // ---------- 进度 ----------
    auto *progRow = new QHBoxLayout;
    m_progress = new QProgressBar(this);
    m_progress->setRange(0, 100);
    m_progress->setValue(0);
    m_progress->setFormat(QStringLiteral("%p%"));
    m_stage = caption(QStringLiteral("就绪"), this);
    m_stage->setMinimumWidth(320);
    progRow->addWidget(m_progress, 1);
    progRow->addWidget(m_stage);
    root->addLayout(progRow);

    // ---------- 对比表 ----------
    m_table = new QTableWidget(4, 3, this);
    m_table->setHorizontalHeaderLabels(
        {QStringLiteral("指标"), QStringLiteral("FP32 (ONNX)"), QStringLiteral("INT8 (量化)")});
    m_table->verticalHeader()->setVisible(false);
    m_table->setSelectionMode(QAbstractItemView::NoSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_table->setFixedHeight(160);
    const QStringList rows{QStringLiteral("模型体积"), QStringLiteral("验证集准确率"),
                          QStringLiteral("单张推理耗时"), QStringLiteral("相对提速")};
    for (int i = 0; i < rows.size(); ++i)
        m_table->setItem(i, 0, cell(rows[i], true));
    m_table->setItem(0, 1, cell(QStringLiteral("—")));
    m_table->setItem(1, 1, cell(QStringLiteral("—")));
    m_table->setItem(2, 1, cell(QStringLiteral("—")));
    m_table->setItem(3, 1, cell(QStringLiteral("1.00×")));
    m_table->setItem(0, 2, cell(QStringLiteral("—")));
    m_table->setItem(1, 2, cell(QStringLiteral("—")));
    m_table->setItem(2, 2, cell(QStringLiteral("—")));
    m_table->setItem(3, 2, cell(QStringLiteral("—")));
    root->addWidget(m_table);

    m_summary = caption(QStringLiteral("尚未量化"), this);
    m_summary->setStyleSheet(QStringLiteral("color:%1;font-size:13px;").arg(Theme::Text.name()));
    root->addWidget(m_summary);

    // ---------- 日志 ----------
    m_log = new LogView(this);
    root->addWidget(m_log, 1);

    // ---------- 进程 ----------
    m_worker = new PyWorker(this);
    connect(m_worker, &PyWorker::logLine, this, [this](const QString &line) {
        m_log->appendLine(line);
    });
    connect(m_worker, &PyWorker::jsonEvent, this, &QuantPage::handleEvent);
    connect(m_worker, &PyWorker::failed, this, [this](const QString &msg) {
        m_log->appendError(msg);
        setRunning(false);
    });
    connect(m_worker, &PyWorker::finished, this, [this](int code) {
        setRunning(false);
        if (code != 0)
            m_stage->setText(QStringLiteral("量化失败（code %1），详见日志").arg(code));
    });

    connect(m_start, &QPushButton::clicked, this, &QuantPage::startQuantize);
    connect(m_open, &QPushButton::clicked, this, &QuantPage::openOutputDir);
}

void QuantPage::configure(const QString &python, const QString &projectRoot)
{
    m_python = python;
    m_root = projectRoot;
    loadLastReport();   // 工程目录确定后再找历史报告
}

void QuantPage::setDefaultPt(const QString &ptPath)
{
    if (m_pt->text().trimmed().isEmpty())
        m_pt->setText(QDir::toNativeSeparators(ptPath));
}

void QuantPage::setRunning(bool running)
{
    m_running = running;
    m_start->setEnabled(!running);
    m_start->setText(running ? QStringLiteral("量化中…") : QStringLiteral("开始量化"));
}

void QuantPage::startQuantize()
{
    if (m_running)
        return;
    if (m_python.isEmpty() || m_root.isEmpty()) {
        m_log->appendError(QStringLiteral("请先在顶部设置 Python 解释器与工程目录"));
        return;
    }
    QString pt = m_pt->text().trimmed();
    if (pt.isEmpty()) {
        m_log->appendError(QStringLiteral("请先指定 best.pt 权重路径"));
        return;
    }

    m_log->clear();
    m_progress->setValue(0);
    m_stage->setText(QStringLiteral("启动中…"));

    m_worker->setProgram(m_python);
    m_worker->setWorkingDir(m_root);
    const QStringList args{
        QStringLiteral("scripts/qt_quantize.py"),
        QStringLiteral("--pt"), pt,
        QStringLiteral("--out"), QStringLiteral("%1/%2").arg(m_root, m_out->text().trimmed()),
        QStringLiteral("--calib"), QString::number(m_calib->value()),
        QStringLiteral("--samples"), QString::number(m_samples->value())};
    if (!m_worker->start(args)) {
        m_stage->setText(QStringLiteral("启动失败"));
        return;
    }
    setRunning(true);
    emit statusMessage(QStringLiteral("量化已启动"));
}

void QuantPage::openOutputDir()
{
    const QString dir = QDir(m_root).filePath(m_out->text().trimmed());
    QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

void QuantPage::handleEvent(const QJsonObject &obj)
{
    const QString type = obj.value(QStringLiteral("t")).toString();

    if (type == QStringLiteral("stage")) {
        const QString name = obj.value(QStringLiteral("name")).toString();
        const QString msg = obj.value(QStringLiteral("msg")).toString();
        m_stage->setText(msg);
        m_log->appendLine(QStringLiteral("[%1] %2").arg(name, msg), QStringLiteral("stage"));
        if (name == QStringLiteral("export"))
            m_progress->setValue(15);
        else if (name == QStringLiteral("data"))
            m_progress->setValue(25);
        else if (name == QStringLiteral("quant"))
            m_progress->setValue(qMax(m_progress->value(), 60));
        else if (name == QStringLiteral("eval"))
            m_progress->setValue(85);
        return;
    }

    if (type == QStringLiteral("progress")) {
        const int cur = obj.value(QStringLiteral("cur")).toInt();
        const int total = qMax(1, obj.value(QStringLiteral("total")).toInt());
        m_progress->setValue(25 + int(35.0 * cur / total));
        return;
    }

    if (type == QStringLiteral("error")) {
        m_log->appendError(obj.value(QStringLiteral("msg")).toString());
        m_stage->setText(QStringLiteral("量化出错"));
        setRunning(false);
        return;
    }

    if (type == QStringLiteral("done")) {
        applyReport(obj, false);

        m_log->appendOk(QStringLiteral("量化完成：%1").arg(
            QDir::toNativeSeparators(obj.value(QStringLiteral("int8")).toString())));
        m_progress->setValue(100);
        m_stage->setText(QStringLiteral("量化完成"));
        setRunning(false);

        emit quantized(obj.value(QStringLiteral("fp32")).toString(),
                       obj.value(QStringLiteral("int8")).toString());
        emit quantReported(obj);
    }
}

void QuantPage::applyReport(const QJsonObject &obj, bool fromHistory)
{
    const double mb32 = obj.value(QStringLiteral("fp32_mb")).toDouble();
    const double mb8 = obj.value(QStringLiteral("int8_mb")).toDouble();
    const double a32 = obj.value(QStringLiteral("acc_fp32")).toDouble();
    const double a8 = obj.value(QStringLiteral("acc_int8")).toDouble();
    const double t32 = obj.value(QStringLiteral("ms_fp32")).toDouble();
    const double t8 = obj.value(QStringLiteral("ms_int8")).toDouble();
    const int samples = obj.value(QStringLiteral("samples")).toInt();

    m_table->item(0, 1)->setText(QStringLiteral("%1 MB").arg(mb32, 0, 'f', 2));
    m_table->item(0, 2)->setText(QStringLiteral("%1 MB").arg(mb8, 0, 'f', 2));
    m_table->item(1, 1)->setText(QStringLiteral("%1%").arg(a32 * 100, 0, 'f', 2));
    m_table->item(1, 2)->setText(QStringLiteral("%1%").arg(a8 * 100, 0, 'f', 2));
    m_table->item(2, 1)->setText(QStringLiteral("%1 ms").arg(t32, 0, 'f', 1));
    m_table->item(2, 2)->setText(QStringLiteral("%1 ms").arg(t8, 0, 'f', 1));
    const double speed = t8 > 0 ? t32 / t8 : 0.0;
    m_table->item(3, 2)->setText(QStringLiteral("%1×").arg(speed, 0, 'f', 2));

    QString text = QStringLiteral(
        "体积 %1× 压缩，速度 %2×，准确率变化 %3 个百分点（%4 张验证图）")
                       .arg(mb32 / qMax(mb8, 0.001), 0, 'f', 2)
                       .arg(speed, 0, 'f', 2)
                       .arg((a8 - a32) * 100, 0, 'f', 2)
                       .arg(samples);
    if (fromHistory) {
        const QString when = obj.value(QStringLiteral("time")).toString();
        text.prepend(when.isEmpty() ? QStringLiteral("[上次结果] ")
                                    : QStringLiteral("[上次结果 %1] ").arg(when));
        m_stage->setText(QStringLiteral("已有量化模型"));
        m_log->appendInfo(QStringLiteral("已载入上次量化报告：%1")
                              .arg(QDir::toNativeSeparators(
                                  QDir(m_out->text()).filePath(QStringLiteral("quant_report.json")))));
    }
    m_summary->setText(text);
}

void QuantPage::loadLastReport()
{
    // 已经有结果（本次跑过或已载入过）就不再覆盖
    if (m_summary->text() != QStringLiteral("尚未量化"))
        return;
    QString dir = m_out->text().trimmed();
    if (dir.isEmpty())
        return;
    if (QDir::isRelativePath(dir) && !m_root.isEmpty())
        dir = QDir(m_root).filePath(dir);

    const QString path = QDir(dir).filePath(QStringLiteral("quant_report.json"));
    QFile f(path);
    if (!f.exists() || !f.open(QIODevice::ReadOnly))
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    f.close();
    if (!doc.isObject())
        return;
    applyReport(doc.object(), true);
    m_progress->setValue(100);
}
