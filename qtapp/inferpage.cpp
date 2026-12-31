#include "inferpage.h"

#include "resultbars.h"
#include "servicehub.h"
#include "theme.h"

#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QMimeData>
#include <QMouseEvent>
#include <QPixmap>
#include <QPushButton>
#include <QShortcut>
#include <QSplitter>
#include <QVBoxLayout>

namespace {

bool looksLikeImage(const QString &path)
{
    static const QStringList exts{QStringLiteral("jpg"), QStringLiteral("jpeg"),
                                  QStringLiteral("png"), QStringLiteral("bmp"),
                                  QStringLiteral("webp")};
    return exts.contains(QFileInfo(path).suffix().toLower());
}

// 支持拖拽/双击的预览控件（用回调，避免额外的 moc 文件）
class ImageDrop : public QLabel
{
public:
    std::function<void(const QString &)> onFile;

    explicit ImageDrop(QWidget *parent = nullptr)
        : QLabel(parent)
    {
        setAcceptDrops(true);
        setAlignment(Qt::AlignCenter);
        setMinimumSize(360, 320);
        setText(QStringLiteral("把图片拖到这里\n或双击选择"));
        setStyleSheet(QStringLiteral(
            "background:#FFFFFF;border:1px dashed %1;border-radius:8px;color:%2;font-size:13px;")
                          .arg(Theme::Border.name(), Theme::TextFaint.name()));
    }

protected:
    void dragEnterEvent(QDragEnterEvent *e) override
    {
        if (e->mimeData()->hasUrls())
            e->acceptProposedAction();
    }

    void dropEvent(QDropEvent *e) override
    {
        const auto urls = e->mimeData()->urls();
        for (const auto &u : urls) {
            const QString f = u.toLocalFile();
            if (looksLikeImage(f) && onFile) {
                onFile(f);
                return;
            }
        }
    }

    void mouseDoubleClickEvent(QMouseEvent *) override
    {
        if (onFile)
            onFile(QString());
    }
};

} // namespace

InferPage::InferPage(ServiceHub *hub, QWidget *parent)
    : QWidget(parent)
    , m_hub(hub)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(12);

    m_title = new QLabel(QStringLiteral("实时推理"), this);
    m_title->setFont(Theme::uiFont(15, true));
    m_desc = new QLabel(this);
    m_desc->setWordWrap(true);
    m_desc->setStyleSheet(QStringLiteral("color:%1;font-size:12px;").arg(Theme::TextDim.name()));
    root->addWidget(m_title);
    root->addWidget(m_desc);

    // 工具条
    auto *bar = new QHBoxLayout;
    m_choose = new QPushButton(QStringLiteral("选择图片"), this);
    m_choose->setObjectName(QStringLiteral("primary"));
    m_choose->setMinimumHeight(34);
    m_choose->setMinimumWidth(110);
    m_rerun = new QPushButton(QStringLiteral("重新推理 (F5)"), this);
    m_rerun->setMinimumHeight(34);
    m_rerun->setEnabled(false);
    m_fileLabel = new QLabel(QStringLiteral("尚未选择图片"), this);
    m_fileLabel->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::TextDim.name()));
    bar->addWidget(m_choose);
    bar->addSpacing(8);
    bar->addWidget(m_rerun);
    bar->addSpacing(10);
    bar->addWidget(m_fileLabel, 1);
    root->addLayout(bar);

    // 主体：左预览 / 右结果
    auto *split = new QSplitter(Qt::Horizontal, this);
    split->setChildrenCollapsible(false);

    auto *drop = new ImageDrop(split);
    drop->onFile = [this](const QString &path) {
        if (path.isEmpty())
            chooseImage();
        else
            handleFile(path);
    };
    m_preview = drop;
    split->addWidget(drop);

    auto *right = new QWidget(split);
    auto *rl = new QVBoxLayout(right);
    rl->setContentsMargins(0, 0, 0, 0);
    rl->setSpacing(10);
    m_slotHost = new QWidget(right);
    m_slotHost->setLayout(new QVBoxLayout);
    m_slotHost->layout()->setContentsMargins(0, 0, 0, 0);
    m_slotHost->layout()->setSpacing(10);
    rl->addWidget(m_slotHost, 1);
    split->addWidget(right);
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 2);
    root->addWidget(split, 1);

    // 底部汇总条：两个后端都出结果后填内容
    m_summary = new QLabel(this);
    m_summary->setWordWrap(true);
    m_summary->setStyleSheet(QStringLiteral(
        "background:#F4F6FA;border:1px solid %1;border-radius:6px;"
        "padding:8px 12px;color:%2;font-size:12px;")
                                 .arg(Theme::Border.name(), Theme::TextDim.name()));
    m_summary->setText(QStringLiteral("推理完成后这里会显示两个后端的耗时对比与结论一致性。"));
    root->addWidget(m_summary);

    connect(m_choose, &QPushButton::clicked, this, &InferPage::chooseImage);
    connect(m_rerun, &QPushButton::clicked, this, &InferPage::rerun);

    // F5 重跑当前图片，方便反复观察耗时
    auto *f5 = new QShortcut(QKeySequence(Qt::Key_F5), this);
    connect(f5, &QShortcut::activated, this, &InferPage::rerun);
}

void InferPage::setHeader(const QString &title, const QString &description)
{
    m_title->setText(title);
    m_desc->setText(description);
}

void InferPage::setSlots(const QVector<QPair<QString, QString>> &slotList)
{
    auto *lay = qobject_cast<QVBoxLayout *>(m_slotHost->layout());
    while (QLayoutItem *item = lay->takeAt(0)) {
        if (QWidget *w = item->widget())
            w->deleteLater();
        delete item;
    }
    m_slots.clear();

    for (const auto &pair : slotList) {
        auto *card = new QFrame(m_slotHost);
        card->setObjectName(QStringLiteral("card"));
        auto *v = new QVBoxLayout(card);
        v->setContentsMargins(12, 10, 12, 10);
        v->setSpacing(6);

        auto *head = new QHBoxLayout;
        auto *name = new QLabel(pair.second, card);
        name->setFont(Theme::uiFont(10, true));
        auto *info = new QLabel(QStringLiteral("待推理"), card);
        info->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        info->setStyleSheet(QStringLiteral("color:%1;font-size:12px;").arg(Theme::TextDim.name()));
        head->addWidget(name);
        head->addStretch(1);
        head->addWidget(info);
        v->addLayout(head);

        auto *bars = new ResultBars(card);
        bars->setMinimumHeight(190);
        v->addWidget(bars, 1);

        lay->addWidget(card, 1);
        m_slots.append(Slot{pair.first, pair.second, info, bars});
    }
}

void InferPage::chooseImage()
{
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择矿物图片"), QString(),
        QStringLiteral("图片文件 (*.jpg *.jpeg *.png *.bmp *.webp);;所有文件 (*.*)"));
    if (!path.isEmpty())
        handleFile(path);
}

void InferPage::handleFile(const QString &path)
{
    if (!looksLikeImage(path)) {
        m_fileLabel->setText(QStringLiteral("不支持的文件类型：%1").arg(QFileInfo(path).fileName()));
        return;
    }
    m_current = path;
    m_fileLabel->setText(QDir::toNativeSeparators(path));
    m_rerun->setEnabled(true);

    QPixmap pix(path);
    if (auto *drop = qobject_cast<QLabel *>(m_preview)) {
        if (!pix.isNull()) {
            drop->setPixmap(pix.scaled(drop->size() - QSize(8, 8), Qt::KeepAspectRatio,
                                       Qt::SmoothTransformation));
            drop->setText(QString());
        }
    }
    predict(path);
}

void InferPage::predict(const QString &path)
{
    if (!m_hub)
        return;
    ++m_generation;
    const int gen = m_generation;

    for (int i = 0; i < m_slots.size(); ++i) {
        m_slots[i].info->setText(QStringLiteral("推理中…"));
        m_slots[i].bars->setPlaceholder(QStringLiteral("推理中…"));
        m_slots[i].bars->clearItems();
        m_slots[i].ms = -1.0;
        m_slots[i].top1.clear();
        m_slots[i].p1 = 0.0;
    }
    m_summary->setText(QStringLiteral("推理中…"));

    for (int i = 0; i < m_slots.size(); ++i) {
        const QString backend = m_slots[i].backend;
        m_hub->predict(backend, path, [this, gen, i](const QJsonObject &obj) {
            if (gen != m_generation)
                return; // 已经换了另一张图，丢弃旧结果
            applyResult(i, obj);
        });
    }
    emit statusMessage(QStringLiteral("正在推理 %1").arg(QFileInfo(path).fileName()));
}

void InferPage::applyResult(int slotIndex, const QJsonObject &obj)
{
    if (slotIndex < 0 || slotIndex >= m_slots.size())
        return;
    Slot &slot = m_slots[slotIndex];

    if (obj.value(QStringLiteral("t")).toString() != QStringLiteral("result")) {
        const QString msg = obj.value(QStringLiteral("msg")).toString(QStringLiteral("推理失败"));
        slot.info->setText(QStringLiteral("失败"));
        slot.bars->setPlaceholder(msg);
        emit statusMessage(msg);
        return;
    }

    QVector<QPair<QString, double>> items;
    const QJsonArray top = obj.value(QStringLiteral("top")).toArray();
    for (const auto &v : top) {
        const QJsonObject o = v.toObject();
        items.append({o.value(QStringLiteral("name")).toString(),
                      o.value(QStringLiteral("prob")).toDouble()});
    }
    slot.bars->setItems(items);
    slot.ms = obj.value(QStringLiteral("ms")).toDouble();
    slot.info->setText(QStringLiteral("%1 ms").arg(slot.ms, 0, 'f', 1));
    if (!items.isEmpty()) {
        slot.top1 = items.first().first;
        slot.p1 = items.first().second;
        emit inferenceLogged(m_current, slot.backend, slot.top1, slot.p1, slot.ms);
    }
    emit statusMessage(QStringLiteral("推理完成"));
    updateSummary();
}

void InferPage::rerun()
{
    if (m_current.isEmpty()) {
        chooseImage();
        return;
    }
    predict(m_current);
}

void InferPage::updateSummary()
{
    // 至少两个槽位、且都拿到了结果才汇总
    if (m_slots.size() < 2)
        return;
    for (const Slot &s : m_slots) {
        if (s.ms < 0.0)
            return;
    }

    const Slot &a = m_slots.at(0);
    const Slot &b = m_slots.at(1);
    const bool same = (a.top1 == b.top1);
    QString speedText;
    if (a.ms > 0.5 && b.ms < a.ms * 0.98)
        speedText = QStringLiteral("%1 比 %2 快 %3×")
                        .arg(b.name, a.name, QString::number(a.ms / b.ms, 'f', 2));
    else if (a.ms > 0.5 && b.ms > a.ms * 1.02)
        speedText = QStringLiteral("%1 比 %2 慢 %3×（单张测量有波动，可连按 F5 看稳定值）")
                        .arg(b.name, a.name, QString::number(b.ms / a.ms, 'f', 2));
    else
        speedText = QStringLiteral("两者耗时相当");

    const QString concl = same
        ? QStringLiteral("结论一致：%1").arg(a.top1)
        : QStringLiteral("结论不同：%1 %2% ↔ %3 %4%")
              .arg(a.top1, QString::number(a.p1 * 100.0, 'f', 1),
                   b.top1, QString::number(b.p1 * 100.0, 'f', 1));

    m_summary->setText(QStringLiteral("%1　|　%2（%3 ms vs %4 ms，概率差 %5 个百分点）")
                           .arg(speedText, concl)
                           .arg(a.ms, 0, 'f', 1)
                           .arg(b.ms, 0, 'f', 1)
                           .arg(qAbs(a.p1 - b.p1) * 100.0, 0, 'f', 2));
}
