#include "labelpage.h"

#include "apppaths.h"
#include "theme.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QProcess>
#include <QPushButton>
#include <QResizeEvent>
#include <QShortcut>
#include <QVBoxLayout>

namespace {
QLabel *caption(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    l->setStyleSheet(QStringLiteral("color:%1;font-size:12px;").arg(Theme::TextDim.name()));
    return l;
}

QStringList imageFilters()
{
    return {QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"), QStringLiteral("*.png"),
            QStringLiteral("*.bmp"), QStringLiteral("*.webp")};
}
} // namespace

QStringList LabelPage::classNames()
{
    return {QStringLiteral("biotite"), QStringLiteral("bornite"), QStringLiteral("chrysocolla"),
            QStringLiteral("malachite"), QStringLiteral("muscovite"), QStringLiteral("pyrite"),
            QStringLiteral("quartz")};
}

QString LabelPage::classTitle(int index)
{
    static const QStringList titles{QStringLiteral("黑云母"), QStringLiteral("斑铜矿"),
                                    QStringLiteral("硅孔雀石"), QStringLiteral("孔雀石"),
                                    QStringLiteral("白云母"), QStringLiteral("黄铁矿"),
                                    QStringLiteral("石英")};
    return (index >= 0 && index < titles.size()) ? titles.at(index) : QString();
}

LabelPage::LabelPage(const DbUser &user, QWidget *parent)
    : QWidget(parent)
    , m_user(user)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    // ---------- 标题 ----------
    auto *title = new QLabel(QStringLiteral("图像标注"), this);
    title->setFont(Theme::uiFont(15, true));
    auto *desc = caption(QStringLiteral(
        "对矿物图片逐张查看并分配 7 类类别标签（数字键 1-7 选择，Enter 保存，←/→ 翻页）；"
        "保存后写入数据库 label_record 表与 labels.csv，可同步导出到训练集目录供训练模块使用。"), this);
    desc->setWordWrap(true);
    root->addWidget(title);
    root->addWidget(desc);

    // ---------- 目录行 ----------
    auto *dirRow = new QHBoxLayout;
    dirRow->setSpacing(8);
    dirRow->addWidget(caption(QStringLiteral("标注目录"), this));
    m_dirEdit = new QLineEdit(this);
    m_dirEdit->setReadOnly(true);
    m_dirEdit->setMinimumHeight(30);
    m_pick = new QPushButton(QStringLiteral("选择目录"), this);
    m_refresh = new QPushButton(QStringLiteral("刷新"), this);
    m_labelme = new QPushButton(QStringLiteral("调用 Labelme"), this);
    m_labelme->setToolTip(QStringLiteral("以当前目录启动 Labelme，用于矩形/多边形等精细标注"));
    dirRow->addWidget(m_dirEdit, 1);
    dirRow->addWidget(m_pick);
    dirRow->addWidget(m_refresh);
    dirRow->addWidget(m_labelme);
    root->addLayout(dirRow);

    // ---------- 主体 ----------
    auto *body = new QHBoxLayout;
    body->setSpacing(12);

    // 左侧：图片列表
    auto *leftCard = new QFrame(this);
    leftCard->setObjectName(QStringLiteral("card"));
    leftCard->setFixedWidth(238);
    auto *lv = new QVBoxLayout(leftCard);
    lv->setContentsMargins(10, 10, 10, 10);
    lv->setSpacing(6);
    auto *listTitle = new QLabel(QStringLiteral("待标注图片"), leftCard);
    listTitle->setFont(Theme::uiFont(10, true));
    m_onlyUnlabeled = new QCheckBox(QStringLiteral("只看未标注"), leftCard);
    m_onlyUnlabeled->setChecked(false);
    m_list = new QListWidget(leftCard);
    m_list->setStyleSheet(QStringLiteral(
        "QListWidget { border:1px solid %1; border-radius:6px; background:white; color:%2; }"
        "QListWidget::item { padding:5px 6px; }"
        "QListWidget::item:selected { background:#E8F0FE; color:%3; }")
                              .arg(Theme::Border.name(), Theme::Text.name(), Theme::Accent.name()));
    m_stats = caption(QStringLiteral("共 0 张"), leftCard);
    m_stats->setWordWrap(true);
    lv->addWidget(listTitle);
    lv->addWidget(m_onlyUnlabeled);
    lv->addWidget(m_list, 1);
    lv->addWidget(m_stats);
    body->addWidget(leftCard);

    // 右侧：预览 + 类别选择
    auto *rightCol = new QVBoxLayout;
    rightCol->setSpacing(10);

    auto *previewCard = new QFrame(this);
    previewCard->setObjectName(QStringLiteral("card"));
    auto *pv = new QVBoxLayout(previewCard);
    pv->setContentsMargins(12, 10, 12, 10);
    pv->setSpacing(6);
    m_preview = new QLabel(QStringLiteral("请选择左侧图片"), previewCard);
    m_preview->setAlignment(Qt::AlignCenter);
    m_preview->setMinimumHeight(280);
    m_preview->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_preview->setStyleSheet(QStringLiteral("background:#FAFBFC;border:1px solid %1;border-radius:6px;color:%2;")
                                 .arg(Theme::Border.name(), Theme::TextFaint.name()));
    m_fileInfo = caption(QStringLiteral("尚未选择图片"), previewCard);
    pv->addWidget(m_preview, 1);
    pv->addWidget(m_fileInfo);
    rightCol->addWidget(previewCard, 1);

    auto *classCard = new QFrame(this);
    classCard->setObjectName(QStringLiteral("card"));
    auto *cv = new QVBoxLayout(classCard);
    cv->setContentsMargins(12, 10, 12, 10);
    cv->setSpacing(8);

    auto *classHead = new QHBoxLayout;
    auto *classTitleLabel = new QLabel(QStringLiteral("选择类别（数字键 1-7）"), classCard);
    classTitleLabel->setFont(Theme::uiFont(10, true));
    m_classHint = caption(QStringLiteral("当前类别：未选择"), classCard);
    classHead->addWidget(classTitleLabel);
    classHead->addStretch(1);
    classHead->addWidget(m_classHint);
    cv->addLayout(classHead);

    auto *grid = new QGridLayout;
    grid->setSpacing(8);
    m_group = new QButtonGroup(this);
    m_group->setExclusive(true);
    const QStringList names = classNames();
    m_classBtns.clear();
    for (int i = 0; i < names.size(); ++i) {
        auto *btn = new QPushButton(QStringLiteral("%1  %2\n%3").arg(i + 1).arg(classTitle(i), names.at(i)), classCard);
        btn->setCheckable(true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setMinimumHeight(46);
        btn->setProperty("cls", names.at(i));
        btn->setStyleSheet(QStringLiteral(
            "QPushButton { text-align:left; padding:4px 10px; font-size:12px; }"
            "QPushButton:checked { background:#E8F0FE; border:1px solid %1; color:%1; font-weight:600; }")
                               .arg(Theme::Accent.name()));
        m_group->addButton(btn, i);
        m_classBtns.append(btn);
        grid->addWidget(btn, i / 4, i % 4);
        connect(btn, &QPushButton::toggled, this, [this, btn, i](bool on) {
            Q_UNUSED(i)
            if (!on)
                return;
            m_classHint->setText(QStringLiteral("当前类别：%1（%2）")
                                     .arg(classTitle(classNames().indexOf(btn->property("cls").toString())),
                                          btn->property("cls").toString()));
        });
    }
    for (int c = 0; c < 4; ++c)
        grid->setColumnStretch(c, 1);
    cv->addLayout(grid);

    auto *optRow = new QHBoxLayout;
    optRow->setSpacing(10);
    optRow->addWidget(caption(QStringLiteral("备注"), classCard));
    m_note = new QLineEdit(classCard);
    m_note->setPlaceholderText(QStringLiteral("可选：标本编号、拍摄条件等"));
    m_autoNext = new QCheckBox(QStringLiteral("保存后自动下一张"), classCard);
    m_autoNext->setChecked(true);
    m_exportTrain = new QCheckBox(QStringLiteral("同步到训练集"), classCard);
    m_exportTrain->setChecked(true);
    m_exportTrain->setToolTip(QStringLiteral("保存时把图片复制到 datasets/训练集/<类别>/ 目录"));
    optRow->addWidget(m_note, 1);
    optRow->addWidget(m_autoNext);
    optRow->addWidget(m_exportTrain);
    cv->addLayout(optRow);

    auto *btnRow = new QHBoxLayout;
    m_savedHint = caption(QString(), classCard);
    auto *prev = new QPushButton(QStringLiteral("← 上一张"), classCard);
    auto *save = new QPushButton(QStringLiteral("保存标注 (Enter)"), classCard);
    save->setObjectName(QStringLiteral("primary"));
    save->setMinimumHeight(32);
    auto *next = new QPushButton(QStringLiteral("下一张 →"), classCard);
    btnRow->addWidget(m_savedHint, 1);
    btnRow->addWidget(prev);
    btnRow->addWidget(save);
    btnRow->addWidget(next);
    cv->addLayout(btnRow);

    rightCol->addWidget(classCard);
    body->addLayout(rightCol, 1);
    root->addLayout(body, 1);

    // ---------- 信号 ----------
    connect(m_pick, &QPushButton::clicked, this, &LabelPage::chooseDirectory);
    connect(m_refresh, &QPushButton::clicked, this, &LabelPage::reloadDir);
    connect(m_labelme, &QPushButton::clicked, this, &LabelPage::launchLabelme);
    connect(m_list, &QListWidget::currentRowChanged, this, &LabelPage::onRowChanged);
    connect(m_onlyUnlabeled, &QCheckBox::toggled, this, [this]() { rebuildList(); });
    connect(save, &QPushButton::clicked, this, &LabelPage::saveCurrent);
    connect(prev, &QPushButton::clicked, this, &LabelPage::prevImage);
    connect(next, &QPushButton::clicked, this, &LabelPage::nextImage);

    // 快捷键
    for (int i = 0; i < 7; ++i) {
        auto *sc = new QShortcut(QKeySequence(QString::number(i + 1)), this);
        sc->setContext(Qt::WidgetWithChildrenShortcut);
        connect(sc, &QShortcut::activated, this, [this, i]() { selectClassByIndex(i); });
    }
    auto *enterSc = new QShortcut(QKeySequence(Qt::Key_Return), this);
    enterSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(enterSc, &QShortcut::activated, this, &LabelPage::saveCurrent);
    auto *leftSc = new QShortcut(QKeySequence(Qt::Key_Left), this);
    leftSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(leftSc, &QShortcut::activated, this, &LabelPage::prevImage);
    auto *rightSc = new QShortcut(QKeySequence(Qt::Key_Right), this);
    rightSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(rightSc, &QShortcut::activated, this, &LabelPage::nextImage);

    setProjectRoot(AppPaths::projectRoot());
}

void LabelPage::setProjectRoot(const QString &root)
{
    m_root = root;
    const QString dir = QDir(m_root).filePath(QStringLiteral("datasets/label_samples"));
    openDirectory(QDir(dir).exists() ? dir : m_root);
}

void LabelPage::setPython(const QString &python)
{
    m_python = python;
}

void LabelPage::openDirectory(const QString &dir)
{
    m_dir = QDir::cleanPath(QDir(dir).absolutePath());
    m_dirEdit->setText(QDir::toNativeSeparators(m_dir));
    m_dirEdit->setToolTip(m_dirEdit->text());
    scanDirectory();
}

void LabelPage::chooseDirectory()
{
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("选择待标注图片目录"), m_dir);
    if (!dir.isEmpty())
        openDirectory(dir);
}

void LabelPage::reloadDir()
{
    scanDirectory();
    emit statusMessage(QStringLiteral("已刷新标注目录"));
}

void LabelPage::scanDirectory()
{
    m_files.clear();
    m_labels.clear();
    m_current.clear();

    QDir d(m_dir);
    if (d.exists()) {
        const QStringList names = d.entryList(imageFilters(), QDir::Files, QDir::Name);
        for (const QString &n : names)
            m_files << QDir::cleanPath(d.absoluteFilePath(n));
    }
    const QString prefix = m_dir + QLatin1Char('/');
    const auto all = Database::instance().labelsForDir(m_dir);
    for (const auto &p : all) {
        if (p.first.startsWith(prefix, Qt::CaseInsensitive))
            m_labels.insert(p.first, p.second);
    }
    rebuildList();
}

void LabelPage::rebuildList()
{
    const QString keep = m_current;
    m_updating = true;
    m_list->clear();
    for (const QString &path : m_files) {
        const bool labeled = m_labels.contains(path);
        if (m_onlyUnlabeled->isChecked() && labeled)
            continue;
        const QString name = QFileInfo(path).fileName();
        auto *item = new QListWidgetItem(labeled ? QStringLiteral("✓ %1").arg(name) : QStringLiteral("○ %1").arg(name));
        item->setData(Qt::UserRole, path);
        if (labeled) {
            item->setToolTip(QStringLiteral("%1 → %2").arg(name, m_labels.value(path)));
            item->setForeground(QBrush(Theme::Success));
        }
        m_list->addItem(item);
    }
    int row = 0;
    if (!keep.isEmpty()) {
        for (int i = 0; i < m_list->count(); ++i) {
            if (m_list->item(i)->data(Qt::UserRole).toString() == keep) {
                row = i;
                break;
            }
        }
    }
    m_updating = false;
    if (m_list->count() > 0)
        m_list->setCurrentRow(row);
    onRowChanged(m_list->currentRow());
}

void LabelPage::onRowChanged(int row)
{
    if (m_updating)
        return;
    if (row < 0 || row >= m_list->count()) {
        m_current.clear();
        m_pix = QPixmap();
        m_preview->setText(QStringLiteral("当前目录没有待标注图片"));
        m_fileInfo->setText(QStringLiteral("尚未选择图片"));
        clearClassSelection();
        updateStats();
        return;
    }
    const QString path = m_list->item(row)->data(Qt::UserRole).toString();
    if (path == m_current)
        return;
    m_current = path;
    m_pix.load(path);
    m_note->clear();
    m_savedHint->clear();
    m_fileInfo->setText(QStringLiteral("%1 · %2 × %3").arg(QFileInfo(path).fileName())
                            .arg(m_pix.width()).arg(m_pix.height()));
    if (m_labels.contains(path)) {
        const QString cls = m_labels.value(path);
        const int idx = classNames().indexOf(cls);
        if (idx >= 0)
            m_classBtns.at(idx)->setChecked(true);
        m_savedHint->setText(QStringLiteral("已有标注：%1").arg(cls));
        m_savedHint->setStyleSheet(QStringLiteral("color:%1;font-size:12px;").arg(Theme::TextDim.name()));
    } else {
        clearClassSelection();
    }
    rescalePreview();
    updateStats();
}

void LabelPage::showCurrent()
{
    onRowChanged(m_list->currentRow());
}

void LabelPage::rescalePreview()
{
    if (m_pix.isNull()) {
        m_preview->setPixmap(QPixmap());
        if (m_current.isEmpty())
            m_preview->setText(QStringLiteral("当前目录没有待标注图片"));
        return;
    }
    const QSize target = m_preview->size() - QSize(12, 12);
    m_preview->setPixmap(m_pix.scaled(target.expandedTo(QSize(64, 64)), Qt::KeepAspectRatio, Qt::SmoothTransformation));
}

void LabelPage::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    rescalePreview();
}

void LabelPage::selectClassByIndex(int index)
{
    if (index < 0 || index >= m_classBtns.size())
        return;
    m_classBtns.at(index)->setChecked(true);
}

void LabelPage::clearClassSelection()
{
    m_group->setExclusive(false);
    for (QPushButton *b : m_classBtns)
        b->setChecked(false);
    m_group->setExclusive(true);
    m_classHint->setText(QStringLiteral("当前类别：未选择"));
}

QString LabelPage::currentClass() const
{
    const QAbstractButton *b = m_group->checkedButton();
    return b ? b->property("cls").toString() : QString();
}

void LabelPage::updateStats()
{
    int labeled = 0;
    for (const QString &f : m_files) {
        if (m_labels.contains(f))
            ++labeled;
    }
    const int total = m_files.size();
    const int shown = m_list->count();
    const int cur = m_list->currentRow() + 1;
    m_stats->setText(QStringLiteral("共 %1 张 · 已标注 %2 · 未标注 %3\n列表显示 %4 张 · 当前第 %5 张")
                         .arg(total).arg(labeled).arg(total - labeled).arg(shown).arg(qMax(cur, 0)));
}

void LabelPage::markItem(const QString &path, const QString &className)
{
    for (int i = 0; i < m_list->count(); ++i) {
        auto *item = m_list->item(i);
        if (item->data(Qt::UserRole).toString() == path) {
            item->setText(QStringLiteral("✓ %1").arg(QFileInfo(path).fileName()));
            item->setForeground(QBrush(Theme::Success));
            item->setToolTip(QStringLiteral("%1 → %2").arg(QFileInfo(path).fileName(), className));
            break;
        }
    }
}

void LabelPage::saveCurrent()
{
    if (m_current.isEmpty()) {
        m_savedHint->setText(QStringLiteral("请先选择一张图片"));
        return;
    }
    const QString cls = currentClass();
    if (cls.isEmpty()) {
        m_savedHint->setText(QStringLiteral("请先选择类别（数字键 1-7）"));
        m_savedHint->setStyleSheet(QStringLiteral("color:%1;font-size:12px;").arg(Theme::Danger.name()));
        return;
    }

    const bool doExport = m_exportTrain->isChecked();
    bool copied = false;
    if (doExport) {
        const QString dstDir = QDir(m_root).filePath(QStringLiteral("datasets/训练集/") + cls);
        if (QDir().mkpath(dstDir)) {
            const QString dst = QDir(dstDir).filePath(QFileInfo(m_current).fileName());
            if (QDir::cleanPath(dst) != m_current && !QFile::exists(dst))
                copied = QFile::copy(m_current, dst);
        }
    }

    QString err;
    if (!Database::instance().saveLabel(m_current, cls, m_user.username, m_note->text().trimmed(),
                                        doExport, &err)) {
        m_savedHint->setText(QStringLiteral("保存失败：%1").arg(err));
        m_savedHint->setStyleSheet(QStringLiteral("color:%1;font-size:12px;").arg(Theme::Danger.name()));
        return;
    }
    m_labels.insert(m_current, cls);
    markItem(m_current, cls);
    Database::instance().log(m_user, QStringLiteral("标注"), QStringLiteral("保存标注"),
                             QStringLiteral("%1 → %2%3").arg(QFileInfo(m_current).fileName(), cls,
                                                            doExport ? (copied ? "（已同步训练集）" : "（训练集已存在）") : QString()));
    m_savedHint->setText(QStringLiteral("已保存：%1 → %2%3").arg(QFileInfo(m_current).fileName(), cls,
                                                               doExport ? QStringLiteral("（已同步训练集）") : QString()));
    m_savedHint->setStyleSheet(QStringLiteral("color:%1;font-size:12px;").arg(Theme::Success.name()));
    emit statusMessage(QStringLiteral("标注已保存：%1 → %2").arg(QFileInfo(m_current).fileName(), cls));
    updateStats();

    if (m_autoNext->isChecked()) {
        const int row = m_list->currentRow();
        if (m_onlyUnlabeled->isChecked()) {
            const QString keep = m_current;
            m_current.clear();          // 让 rebuildList 不回到已标注的这张
            Q_UNUSED(keep)
            rebuildList();
        } else if (row + 1 < m_list->count()) {
            m_list->setCurrentRow(row + 1);
        }
    }
}

void LabelPage::selectFirstUnlabeled()
{
    for (int i = 0; i < m_list->count(); ++i) {
        const QString path = m_list->item(i)->data(Qt::UserRole).toString();
        if (!m_labels.contains(path)) {
            m_list->setCurrentRow(i);
            return;
        }
    }
}

void LabelPage::prevImage()
{
    if (m_list->count() == 0)
        return;
    const int row = m_list->currentRow();
    if (row > 0)
        m_list->setCurrentRow(row - 1);
}

void LabelPage::nextImage()
{
    if (m_list->count() == 0)
        return;
    const int row = m_list->currentRow();
    if (row + 1 < m_list->count())
        m_list->setCurrentRow(row + 1);
}

void LabelPage::launchLabelme()
{
    if (m_dir.isEmpty() || !QDir(m_dir).exists()) {
        m_savedHint->setText(QStringLiteral("标注目录不存在"));
        return;
    }
    const QString py = m_python.isEmpty() ? AppPaths::defaultPython(m_root) : m_python;
    const bool ok = QProcess::startDetached(py, {QStringLiteral("-m"), QStringLiteral("labelme"), m_dir}, m_root);
    if (ok) {
        Database::instance().log(m_user, QStringLiteral("标注"), QStringLiteral("调用 Labelme"),
                                 QStringLiteral("标注目录：%1").arg(QDir::toNativeSeparators(m_dir)));
        emit statusMessage(QStringLiteral("已启动 Labelme，可用于矩形/多边形精细标注"));
    } else {
        m_savedHint->setText(QStringLiteral("无法启动 Labelme，请检查 Python 环境"));
        m_savedHint->setStyleSheet(QStringLiteral("color:%1;font-size:12px;").arg(Theme::Danger.name()));
    }
}
