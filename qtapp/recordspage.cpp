#include "recordspage.h"

#include "theme.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {
QLabel *caption(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    l->setStyleSheet(QStringLiteral("color:%1;font-size:12px;").arg(Theme::TextDim.name()));
    return l;
}
} // namespace

RecordsPage::RecordsPage(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    auto *title = new QLabel(QStringLiteral("数据中心"), this);
    title->setFont(Theme::uiFont(15, true));
    auto *desc = caption(QStringLiteral(
        "所有业务数据均保存在 MySQL 8.0 数据库 mineral_workbench 中：标注、训练、量化、推理过程自动落库，"
        "关键操作写入操作日志，可在此按类别查看最新记录。"), this);
    desc->setWordWrap(true);
    root->addWidget(title);
    root->addWidget(desc);

    // 统计卡片
    auto *cards = new QHBoxLayout;
    cards->setSpacing(10);
    cards->addWidget(makeStatCard(QStringLiteral("操作日志"), &m_statLog));
    cards->addWidget(makeStatCard(QStringLiteral("标注记录"), &m_statLabel));
    cards->addWidget(makeStatCard(QStringLiteral("训练记录"), &m_statTrain));
    cards->addWidget(makeStatCard(QStringLiteral("量化记录"), &m_statQuant));
    cards->addWidget(makeStatCard(QStringLiteral("推理记录"), &m_statInfer));
    root->addLayout(cards);

    // 分页签表格
    m_tabs = new QTabWidget(this);
    m_logTable = makeTable();
    m_labelTable = makeTable();
    m_trainTable = makeTable();
    m_quantTable = makeTable();
    m_inferTable = makeTable();
    m_tabs->addTab(m_logTable, QStringLiteral("操作日志"));
    m_tabs->addTab(m_labelTable, QStringLiteral("标注记录"));
    m_tabs->addTab(m_trainTable, QStringLiteral("训练记录"));
    m_tabs->addTab(m_quantTable, QStringLiteral("量化记录"));
    m_tabs->addTab(m_inferTable, QStringLiteral("推理记录"));
    root->addWidget(m_tabs, 1);

    refresh();
}

QFrame *RecordsPage::makeStatCard(const QString &captionText, QLabel **valueOut)
{
    auto *card = new QFrame(this);
    card->setObjectName(QStringLiteral("card"));
    auto *v = new QVBoxLayout(card);
    v->setContentsMargins(14, 10, 14, 10);
    v->setSpacing(2);
    auto *value = new QLabel(QStringLiteral("0"), card);
    value->setFont(Theme::uiFont(20, true));
    value->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::Accent.name()));
    auto *cap = caption(captionText + QStringLiteral("（条）"), card);
    v->addWidget(value);
    v->addWidget(cap);
    *valueOut = value;
    return card;
}

QTableWidget *RecordsPage::makeTable()
{
    auto *table = new QTableWidget(this);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setAlternatingRowColors(false);
    table->verticalHeader()->setVisible(false);
    table->verticalHeader()->setDefaultSectionSize(28);
    table->setShowGrid(false);
    return table;
}

void RecordsPage::fillTable(QTableWidget *table, const Database::Table &data)
{
    table->clear();
    table->setColumnCount(data.headers.size());
    table->setHorizontalHeaderLabels(data.headers);
    table->setRowCount(data.rows.size());
    for (int r = 0; r < data.rows.size(); ++r) {
        const QStringList &row = data.rows.at(r);
        for (int c = 0; c < row.size(); ++c) {
            auto *item = new QTableWidgetItem(row.at(c));
            item->setToolTip(row.at(c));
            if (c == 0 || row.at(c).size() <= 12)
                item->setTextAlignment(Qt::AlignCenter);
            table->setItem(r, c, item);
        }
    }
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->horizontalHeader()->setStretchLastSection(true);
}

void RecordsPage::refresh()
{
    Database &db = Database::instance();
    m_statLog->setText(QString::number(db.countOf(QStringLiteral("operation_log"))));
    m_statLabel->setText(QString::number(db.countOf(QStringLiteral("label_record"))));
    m_statTrain->setText(QString::number(db.countOf(QStringLiteral("train_record"))));
    m_statQuant->setText(QString::number(db.countOf(QStringLiteral("quant_record"))));
    m_statInfer->setText(QString::number(db.countOf(QStringLiteral("infer_record"))));

    fillTable(m_logTable, db.queryLogs(200));
    fillTable(m_labelTable, db.queryLabels());
    fillTable(m_trainTable, db.queryTrains());
    fillTable(m_quantTable, db.queryQuants());
    fillTable(m_inferTable, db.queryInfers(300));
}
