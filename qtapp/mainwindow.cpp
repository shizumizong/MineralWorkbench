#include "mainwindow.h"

#include "apppaths.h"
#include "inferpage.h"
#include "labelpage.h"
#include "quantpage.h"
#include "recordspage.h"
#include "servicehub.h"
#include "theme.h"
#include "trainpage.h"

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QStatusBar>
#include <QTabWidget>
#include <QToolBar>
#include <QUrl>
#include <QVBoxLayout>

namespace {

// 从 runs/*/args.yaml 里读 epochs，用它区分"真训练"和临时试跑
int readEpochs(const QString &argsYaml)
{
    QFile f(argsYaml);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return -1;
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine()).trimmed();
        if (line.startsWith(QStringLiteral("epochs:"))) {
            bool ok = false;
            const int v = line.section(QLatin1Char(':'), 1).trimmed().toInt(&ok);
            return ok ? v : -1;
        }
    }
    return -1;
}

// 默认权重：训练轮数最多的那个（同样轮数取最新）
QString detectLatestPt(const QString &root)
{
    QDir runs(QDir(root).filePath(QStringLiteral("runs")));
    QString best;
    QDateTime bestTime;
    int bestEpochs = -1;
    const auto dirs = runs.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &d : dirs) {
        const QFileInfo fi(runs.filePath(d + QStringLiteral("/weights/best.pt")));
        if (!fi.exists())
            continue;
        const int epochs = readEpochs(runs.filePath(d + QStringLiteral("/args.yaml")));
        if (epochs > bestEpochs || (epochs == bestEpochs && fi.lastModified() > bestTime)) {
            best = fi.absoluteFilePath();
            bestTime = fi.lastModified();
            bestEpochs = epochs;
        }
    }
    return best;
}

QString pageTitle(const QString &code)
{
    static const QHash<QString, QString> titles{
        {QStringLiteral("label"), QStringLiteral("图像标注")},
        {QStringLiteral("train"), QStringLiteral("训练监控")},
        {QStringLiteral("infer"), QStringLiteral("实时推理")},
        {QStringLiteral("quant"), QStringLiteral("模型量化")},
        {QStringLiteral("int8infer"), QStringLiteral("量化推理")},
        {QStringLiteral("records"), QStringLiteral("数据中心")}};
    return titles.value(code);
}

} // namespace

MainWindow::MainWindow(const DbUser &user, QWidget *parent)
    : QMainWindow(parent)
    , m_user(user)
{
    setWindowTitle(QStringLiteral("矿物识别工作台 V2.0 · YOLO26"));
    resize(1280, 880);

    m_hub = new ServiceHub(this);
    buildUi();
    buildMenus();
    buildStatusBar();
    loadSettings();
    applySettings();

    connect(m_hub, &ServiceHub::stateChanged, this, &MainWindow::updateStatusBadge);
    connect(m_hub, &ServiceHub::logLine, this, [this](const QString &line) {
        statusBar()->showMessage(line, 4000);
    });
    connect(m_hub, &ServiceHub::ready, this, [this](const QStringList &classes) {
        m_classLabel->setText(QStringLiteral("模型就绪 · 类别：%1").arg(classes.join(QStringLiteral("、"))));
        m_hub->warmup(QStringLiteral("onnx"));
        m_hub->warmup(QStringLiteral("int8"));
    });
    connect(&Database::instance(), &Database::recordChanged, this, [this]() {
        if (m_recordsPage && m_recordsPage->isVisible())
            m_recordsPage->refresh();
    });

    Database::instance().log(m_user, QStringLiteral("认证"), QStringLiteral("登录"),
                             QStringLiteral("角色：%1（%2）").arg(m_user.roleName, m_user.roleCode));
    statusBar()->showMessage(QStringLiteral("欢迎，%1（%2）").arg(m_user.realName, m_user.roleName), 5000);
}

MainWindow::~MainWindow()
{
    saveSettings();
}

void MainWindow::buildUi()
{
    auto *central = new QWidget(this);
    auto *root = new QVBoxLayout(central);
    root->setContentsMargins(14, 10, 14, 8);
    root->setSpacing(8);

    // ---------- 顶部环境卡片 ----------
    auto *header = new QFrame(central);
    header->setObjectName(QStringLiteral("card"));
    auto *hl = new QVBoxLayout(header);
    hl->setContentsMargins(16, 10, 16, 10);
    hl->setSpacing(6);

    auto *titleRow = new QHBoxLayout;
    auto *title = new QLabel(QStringLiteral("矿物识别工作台"), header);
    title->setFont(Theme::uiFont(16, true));
    auto *sub = new QLabel(QStringLiteral("标注 · 训练 · 量化 · 推理 一体化控制台"), header);
    sub->setStyleSheet(QStringLiteral("color:%1;font-size:12px;").arg(Theme::TextDim.name()));
    m_statusBadge = new QLabel(QStringLiteral("推理服务：未启动"), header);
    m_statusBadge->setStyleSheet(QStringLiteral("color:%1;font-size:12px;").arg(Theme::TextDim.name()));
    titleRow->addWidget(title);
    titleRow->addSpacing(10);
    titleRow->addWidget(sub);
    titleRow->addStretch(1);
    titleRow->addWidget(m_statusBadge);
    hl->addLayout(titleRow);

    auto *envRow = new QHBoxLayout;
    envRow->setSpacing(8);
    m_rootEdit = new QLineEdit(header);
    m_rootEdit->setMinimumWidth(340);
    m_pythonEdit = new QLineEdit(header);
    m_pythonEdit->setMinimumWidth(280);

    auto *browseRoot = new QPushButton(QStringLiteral("浏览"), header);
    auto *browsePy = new QPushButton(QStringLiteral("浏览"), header);
    auto *apply = new QPushButton(QStringLiteral("应用"), header);
    apply->setObjectName(QStringLiteral("primary"));

    envRow->addWidget(new QLabel(QStringLiteral("工程目录"), header));
    envRow->addWidget(m_rootEdit, 3);
    envRow->addWidget(browseRoot);
    envRow->addSpacing(10);
    envRow->addWidget(new QLabel(QStringLiteral("Python"), header));
    envRow->addWidget(m_pythonEdit, 2);
    envRow->addWidget(browsePy);
    envRow->addSpacing(10);
    envRow->addWidget(apply);
    hl->addLayout(envRow);

    m_classLabel = new QLabel(QStringLiteral("类别：等待推理服务就绪…"), header);
    m_classLabel->setStyleSheet(QStringLiteral("color:%1;font-size:12px;").arg(Theme::TextFaint.name()));
    hl->addWidget(m_classLabel);

    root->addWidget(header);

    // ---------- 功能页 ----------
    m_tabs = new QTabWidget(central);
    m_labelPage = new LabelPage(m_user, m_tabs);
    m_trainPage = new TrainPage(m_tabs);
    m_inferPage = new InferPage(m_hub, m_tabs);
    m_inferPage->setHeader(QStringLiteral("实时推理"),
                           QStringLiteral("左侧选图或直接把图片拖进来，右侧同时给出 PyTorch 与 ONNX 两个后端的结果，"
                                          "模型常驻内存，不需要每次重新加载。"));
    m_inferPage->setSlots({{QStringLiteral("pt"), QStringLiteral("PyTorch 原生 (best.pt)")},
                           {QStringLiteral("onnx"), QStringLiteral("ONNX FP32")}});

    m_quantPage = new QuantPage(m_tabs);

    m_int8Page = new InferPage(m_hub, m_tabs);
    m_int8Page->setHeader(QStringLiteral("量化推理"),
                          QStringLiteral("使用 INT8 量化模型推理，并与 FP32 结果并排对比：同一张图、同一套预处理，"
                                         "可以看出量化带来的速度提升与精度损失。"));
    m_int8Page->setSlots({{QStringLiteral("onnx"), QStringLiteral("FP32 参考")},
                          {QStringLiteral("int8"), QStringLiteral("INT8 量化模型")}});

    m_recordsPage = new RecordsPage(m_tabs);

    m_pageByCode.insert(QStringLiteral("label"), m_labelPage);
    m_pageByCode.insert(QStringLiteral("train"), m_trainPage);
    m_pageByCode.insert(QStringLiteral("infer"), m_inferPage);
    m_pageByCode.insert(QStringLiteral("quant"), m_quantPage);
    m_pageByCode.insert(QStringLiteral("int8infer"), m_int8Page);
    m_pageByCode.insert(QStringLiteral("records"), m_recordsPage);
    addPageTabs();

    root->addWidget(m_tabs, 1);
    setCentralWidget(central);

    connect(browseRoot, &QPushButton::clicked, this, &MainWindow::browseRoot);
    connect(browsePy, &QPushButton::clicked, this, &MainWindow::browsePython);
    connect(apply, &QPushButton::clicked, this, &MainWindow::applySettings);
    connect(m_trainPage, &TrainPage::statusMessage, this,
            [this](const QString &m) { statusBar()->showMessage(m, 4000); });
    connect(m_inferPage, &InferPage::statusMessage, this,
            [this](const QString &m) { statusBar()->showMessage(m, 4000); });
    connect(m_int8Page, &InferPage::statusMessage, this,
            [this](const QString &m) { statusBar()->showMessage(m, 4000); });
    connect(m_quantPage, &QuantPage::statusMessage, this,
            [this](const QString &m) { statusBar()->showMessage(m, 4000); });
    connect(m_labelPage, &LabelPage::statusMessage, this,
            [this](const QString &m) { statusBar()->showMessage(m, 4000); });
    connect(m_quantPage, &QuantPage::quantized, this, &MainWindow::onQuantized);
    connect(m_quantPage, &QuantPage::quantReported, this, &MainWindow::onQuantReported);

    // 业务记录落库
    connect(m_trainPage, &TrainPage::trainingStarted, this, &MainWindow::onTrainingStarted);
    connect(m_trainPage, &TrainPage::trainingFinished, this, &MainWindow::onTrainingFinished);
    connect(m_inferPage, &InferPage::inferenceLogged, this, &MainWindow::onInference);
    connect(m_int8Page, &InferPage::inferenceLogged, this, &MainWindow::onInference);

    connect(m_tabs, &QTabWidget::currentChanged, this, [this](int) {
        if (m_tabs->currentWidget() == m_recordsPage && m_recordsPage)
            m_recordsPage->refresh();
    });
}

void MainWindow::addPageTabs()
{
    // 按任务顺序添加当前角色被授权的页面（RBAC：菜单数据来自 sys_role_menu）
    static const QStringList order{QStringLiteral("label"), QStringLiteral("train"),
                                   QStringLiteral("infer"), QStringLiteral("quant"),
                                   QStringLiteral("int8infer"), QStringLiteral("records")};
    for (const QString &code : order) {
        if (m_user.menus.contains(code) && m_pageByCode.contains(code))
            m_tabs->addTab(m_pageByCode.value(code), pageTitle(code));
    }
    // 角色至少有一个页面；若数据异常则退化为全部页面，避免空白窗口
    if (m_tabs->count() == 0) {
        for (const QString &code : order)
            m_tabs->addTab(m_pageByCode.value(code), pageTitle(code));
    }
}

QAction *MainWindow::makeAction(const QString &text, const QKeySequence &shortcut,
                                const QString &menuCode, const std::function<void()> &slot)
{
    auto *act = new QAction(text, this);
    if (!shortcut.isEmpty())
        act->setShortcut(shortcut);
    connect(act, &QAction::triggered, this, [slot]() {
        if (slot)
            slot();
    });
    if (!menuCode.isEmpty())
        m_pageActions.insert(menuCode, act);
    return act;
}

void MainWindow::buildMenus()
{
    QMenuBar *mb = menuBar();

    // ---- 文件 ----
    QMenu *file = mb->addMenu(QStringLiteral("文件(&F)"));
    file->addAction(makeAction(QStringLiteral("打开图片..."), QKeySequence(QStringLiteral("Ctrl+O")), QString(),
                               [this]() { chooseImage(); }));
    file->addAction(makeAction(QStringLiteral("选择标注目录..."), QKeySequence(), QString(),
                               [this]() { chooseAnnotationDir(); }));
    file->addSeparator();
    file->addAction(makeAction(QStringLiteral("退出"), QKeySequence(QStringLiteral("Ctrl+Q")), QString(),
                               [this]() { close(); }));

    // ---- 编辑 ----
    QMenu *edit = mb->addMenu(QStringLiteral("编辑(&E)"));
    edit->addAction(makeAction(QStringLiteral("刷新数据中心"), QKeySequence(QStringLiteral("Ctrl+R")), QString(),
                               [this]() { refreshRecords(); }));
    edit->addAction(makeAction(QStringLiteral("修改密码..."), QKeySequence(), QString(),
                               [this]() { changePassword(); }));

    // ---- 视图 ----
    QMenu *view = mb->addMenu(QStringLiteral("视图(&V)"));

    // ---- 工具栏 ----
    m_toolBar = addToolBar(QStringLiteral("主工具栏"));
    m_toolBar->setObjectName(QStringLiteral("mainToolBar"));
    m_toolBar->setMovable(false);
    m_toolBar->setToolButtonStyle(Qt::ToolButtonTextOnly);

    view->addAction(m_toolBar->toggleViewAction());
    m_toolBar->toggleViewAction()->setText(QStringLiteral("显示工具栏"));
    view->addSeparator();

    // 页面切换动作：加入“视图”菜单、工具栏，并绑定 Ctrl+1..6
    int idx = 0;
    for (int i = 0; i < m_tabs->count(); ++i) {
        QWidget *page = m_tabs->widget(i);
        const QString code = m_pageByCode.key(page);
        if (code.isEmpty())
            continue;
        ++idx;
        auto *act = makeAction(pageTitle(code), QKeySequence(QStringLiteral("Ctrl+%1").arg(idx)), code,
                               [this, page]() { m_tabs->setCurrentWidget(page); });
        view->addAction(act);
        m_toolBar->addAction(act);
    }
    view->addSeparator();
    auto *toolTipAct = new QAction(QStringLiteral("紧凑模式（缩小界面间距）"), this);
    toolTipAct->setCheckable(true);
    connect(toolTipAct, &QAction::toggled, this, [this](bool on) {
        m_tabs->setStyleSheet(on ? QStringLiteral("QTabBar::tab { padding:4px 12px; }") : QString());
    });
    view->addAction(toolTipAct);

    // ---- 工具 ----
    QMenu *tools = mb->addMenu(QStringLiteral("工具(&T)"));
    tools->addAction(makeAction(QStringLiteral("打开工程目录"), QKeySequence(), QString(), [this]() {
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_rootEdit->text().trimmed()));
    }));
    tools->addAction(makeAction(QStringLiteral("打开数据目录"), QKeySequence(), QString(), [this]() {
        QDesktopServices::openUrl(QUrl::fromLocalFile(QDir(m_rootEdit->text().trimmed()).filePath(QStringLiteral("data"))));
    }));
    tools->addAction(makeAction(QStringLiteral("重新加载推理服务"), QKeySequence(), QString(), [this]() {
        m_hub->restart();
        m_hub->ensureStarted();
        statusBar()->showMessage(QStringLiteral("正在重新加载推理服务…"), 4000);
    }));
    tools->addSeparator();
    tools->addAction(makeAction(QStringLiteral("切换账号..."), QKeySequence(), QString(),
                                [this]() { switchAccount(); }));

    // ---- 帮助 ----
    QMenu *help = mb->addMenu(QStringLiteral("帮助(&H)"));
    help->addAction(makeAction(QStringLiteral("使用说明"), QKeySequence(QStringLiteral("F1")), QString(),
                               [this]() { showManual(); }));
    help->addAction(makeAction(QStringLiteral("关于矿物识别工作台"), QKeySequence(), QString(),
                               [this]() { showAbout(); }));
}

void MainWindow::buildStatusBar()
{
    statusBar()->showMessage(QStringLiteral("就绪"));
    m_userLabel = new QLabel(QStringLiteral("当前用户：%1（%2）").arg(m_user.realName, m_user.roleName), this);
    m_userLabel->setStyleSheet(QStringLiteral("color:%1;font-size:12px;padding:0 10px;").arg(Theme::TextDim.name()));
    auto *cr = new QLabel(QStringLiteral("© 2026 中国计量大学 信息工程学院 · 矿物识别工作台 V2.0"), this);
    cr->setStyleSheet(QStringLiteral("color:%1;font-size:12px;padding:0 10px;").arg(Theme::TextFaint.name()));
    statusBar()->addPermanentWidget(m_userLabel);
    statusBar()->addPermanentWidget(cr);
}

QString MainWindow::detectProjectRoot() const
{
    return QDir::toNativeSeparators(AppPaths::projectRoot());
}

QString MainWindow::detectPython() const
{
    return AppPaths::defaultPython(m_rootEdit->text().trimmed());
}

void MainWindow::loadSettings()
{
    QSettings st;
    const QString root = st.value(QStringLiteral("env/root")).toString();
    const bool rootOk = !root.isEmpty()
                        && QFileInfo::exists(QDir(root).filePath(QStringLiteral("scripts/qt_train.py")));
    m_rootEdit->setText(rootOk ? QDir::toNativeSeparators(root) : detectProjectRoot());

    const QString py = st.value(QStringLiteral("env/python")).toString();
    const QString defPy = detectPython();
    // 工程内存在 .venv 时优先使用（Python 环境已迁移到工作区）
    if (QFileInfo::exists(QDir(m_rootEdit->text()).filePath(QStringLiteral(".venv/Scripts/python.exe"))))
        m_pythonEdit->setText(defPy);
    else
        m_pythonEdit->setText(py.isEmpty() || !QFileInfo::exists(py) ? defPy : py);
}

void MainWindow::saveSettings()
{
    QSettings st;
    st.setValue(QStringLiteral("env/root"), m_rootEdit->text().trimmed());
    st.setValue(QStringLiteral("env/python"), m_pythonEdit->text().trimmed());
}

void MainWindow::browseRoot()
{
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("选择工程目录（包含 scripts/ 的目录）"),
                                                          m_rootEdit->text());
    if (!dir.isEmpty()) {
        m_rootEdit->setText(QDir::toNativeSeparators(dir));
        applySettings();
    }
}

void MainWindow::browsePython()
{
    const QString exe = QFileDialog::getOpenFileName(this, QStringLiteral("选择 python.exe"), m_pythonEdit->text(),
                                                     QStringLiteral("可执行文件 (*.exe)"));
    if (!exe.isEmpty()) {
        m_pythonEdit->setText(QDir::toNativeSeparators(exe));
        applySettings();
    }
}

void MainWindow::applySettings()
{
    const QString root = m_rootEdit->text().trimmed();
    const QString python = m_pythonEdit->text().trimmed();

    m_hub->configure(python, root);
    m_trainPage->configure(python, root);
    m_quantPage->configure(python, root);
    m_quantPage->setDefaultPt(detectLatestPt(root));
    m_labelPage->setProjectRoot(root);
    m_labelPage->setPython(python);
    m_hub->ensureStarted();

    m_statusBadge->setText(QStringLiteral("推理服务：启动中…"));
    statusBar()->showMessage(QStringLiteral("已应用配置"), 3000);
    saveSettings();
}

bool MainWindow::isServiceReady() const
{
    return m_hub && m_hub->isReady();
}

QString MainWindow::activePageCode() const
{
    return m_pageByCode.key(m_tabs->currentWidget());
}

void MainWindow::refreshRecords()
{
    if (m_recordsPage)
        m_recordsPage->refresh();
    statusBar()->showMessage(QStringLiteral("数据中心已刷新"), 3000);
}

void MainWindow::openAnnotationDirectory(const QString &dir)
{
    if (!m_pageByCode.contains(QStringLiteral("label")) || dir.isEmpty())
        return;
    m_tabs->setCurrentWidget(m_labelPage);
    m_labelPage->openDirectory(dir);
}

void MainWindow::openImage(const QString &path)
{
    if (path.isEmpty())
        return;
    const QString abs = QFileInfo(path).absoluteFilePath();
    if (m_pageByCode.contains(QStringLiteral("infer"))) {
        m_tabs->setCurrentWidget(m_inferPage);
        m_inferPage->openImage(abs);
    }
    if (m_pageByCode.contains(QStringLiteral("int8infer")))
        m_int8Page->openImage(abs);
}

void MainWindow::updateStatusBadge(const QString &text)
{
    m_statusBadge->setText(QStringLiteral("推理服务：%1").arg(text));
}

void MainWindow::chooseImage()
{
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择矿物图片"), QString(),
        QStringLiteral("图片文件 (*.jpg *.jpeg *.png *.bmp *.webp);;所有文件 (*.*)"));
    if (!path.isEmpty())
        openImage(path);
}

void MainWindow::chooseAnnotationDir()
{
    if (!m_pageByCode.contains(QStringLiteral("label"))) {
        QMessageBox::warning(this, QStringLiteral("权限不足"), QStringLiteral("当前角色没有图像标注权限。"));
        return;
    }
    m_tabs->setCurrentWidget(m_labelPage);
    m_labelPage->chooseDirectory();
}

void MainWindow::onQuantized(const QString &fp32Path, const QString &int8Path)
{
    Q_UNUSED(fp32Path)
    Q_UNUSED(int8Path)
    // 量化会覆盖 models/ 下的文件，服务里缓存的旧 session 必须失效
    m_hub->restart();
    m_hub->ensureStarted();
    statusBar()->showMessage(QStringLiteral("量化完成，已重新加载 INT8 模型，可切到「量化推理」页测试"), 8000);
    if (m_pageByCode.contains(QStringLiteral("int8infer")))
        m_tabs->setCurrentWidget(m_int8Page);
}

void MainWindow::onQuantReported(const QJsonObject &report)
{
    Database &db = Database::instance();
    db.addQuantRecord(report, m_user.username);
    db.log(m_user, QStringLiteral("量化"), QStringLiteral("量化完成"),
           QStringLiteral("FP32 %1 MB → INT8 %2 MB；准确率 %3% → %4%；单张耗时 %5 ms → %6 ms（%7 张对比样本）")
               .arg(report.value(QStringLiteral("fp32_mb")).toDouble(), 0, 'f', 2)
               .arg(report.value(QStringLiteral("int8_mb")).toDouble(), 0, 'f', 2)
               .arg(report.value(QStringLiteral("acc_fp32")).toDouble() * 100, 0, 'f', 2)
               .arg(report.value(QStringLiteral("acc_int8")).toDouble() * 100, 0, 'f', 2)
               .arg(report.value(QStringLiteral("ms_fp32")).toDouble(), 0, 'f', 1)
               .arg(report.value(QStringLiteral("ms_int8")).toDouble(), 0, 'f', 1)
               .arg(report.value(QStringLiteral("samples")).toInt()));
}

void MainWindow::onInference(const QString &image, const QString &backend, const QString &cls,
                             double prob, double ms)
{
    Database::instance().addInferRecord(image, backend, cls, prob, ms, m_user.username);
}

void MainWindow::onTrainingStarted(const QString &name, const QString &model, int epochs,
                                   int batch, int imgsz, const QString &device)
{
    Database &db = Database::instance();
    m_trainId = db.addTrainStart(name, model, epochs, batch, imgsz, device, m_user.username);
    m_trainName = name;
    db.log(m_user, QStringLiteral("训练"), QStringLiteral("开始训练"),
           QStringLiteral("%1：%2，%3 轮，batch=%4，imgsz=%5，设备 %6")
               .arg(name, model).arg(epochs).arg(batch).arg(imgsz).arg(device));
}

void MainWindow::onTrainingFinished(const QString &name, const QString &bestPath,
                                    double top1, const QString &status)
{
    Database &db = Database::instance();
    db.finishTrain(m_trainId, status, top1, bestPath);
    QString detail = QStringLiteral("%1（%2）").arg(name, status);
    if (top1 >= 0.0)
        detail += QStringLiteral("，验证集 Top-1 = %1%").arg(top1 * 100, 0, 'f', 2);
    if (!bestPath.isEmpty())
        detail += QStringLiteral("，最佳权重：%1").arg(QDir::toNativeSeparators(bestPath));
    db.log(m_user, QStringLiteral("训练"),
           status == QStringLiteral("已完成") ? QStringLiteral("训练完成") : QStringLiteral("训练%1").arg(status),
           detail);
    m_trainId = -1;
}

void MainWindow::changePassword()
{
    bool ok = false;
    const QString oldPwd = QInputDialog::getText(this, QStringLiteral("修改密码"), QStringLiteral("原密码："),
                                                 QLineEdit::Password, QString(), &ok);
    if (!ok || oldPwd.isEmpty())
        return;
    const QString newPwd = QInputDialog::getText(this, QStringLiteral("修改密码"),
                                                 QStringLiteral("新密码（至少 6 位）："), QLineEdit::Password, QString(), &ok);
    if (!ok || newPwd.isEmpty())
        return;
    const QString confirm = QInputDialog::getText(this, QStringLiteral("修改密码"), QStringLiteral("确认新密码："),
                                                  QLineEdit::Password, QString(), &ok);
    if (!ok)
        return;
    if (newPwd != confirm) {
        QMessageBox::warning(this, QStringLiteral("修改密码"), QStringLiteral("两次输入的新密码不一致。"));
        return;
    }
    QString err;
    if (!Database::instance().changePassword(m_user.id, oldPwd, newPwd, &err)) {
        QMessageBox::warning(this, QStringLiteral("修改密码失败"), err);
        Database::instance().log(m_user, QStringLiteral("认证"), QStringLiteral("修改密码"), err, QStringLiteral("失败"));
        return;
    }
    Database::instance().log(m_user, QStringLiteral("认证"), QStringLiteral("修改密码"), QStringLiteral("密码修改成功"));
    QMessageBox::information(this, QStringLiteral("修改密码"), QStringLiteral("密码修改成功。"));
}

void MainWindow::showManual()
{
    QMessageBox box(this);
    box.setWindowTitle(QStringLiteral("使用说明"));
    box.setTextFormat(Qt::RichText);
    box.setText(QStringLiteral(
        "<h3>矿物识别工作台使用流程</h3>"
        "<ol>"
        "<li><b>图像标注</b>：选择目录 → 数字键 1-7 选类别 → Enter 保存（可同步到 datasets/训练集）；"
        "需要矩形/多边形标注时可点击「调用 Labelme」。</li>"
        "<li><b>训练监控</b>：配置模型、轮数、批大小与设备后开始训练，loss 与 Top-1 曲线实时刷新，结果写入 train_record。</li>"
        "<li><b>模型量化</b>：选择一个 best.pt，导出 ONNX（opset 13）并做 ONNX Runtime 静态 INT8 量化，自动给出体积/精度/耗时对比。</li>"
        "<li><b>实时推理</b>：选择或拖入矿物图片，同时对比 PyTorch 与 ONNX FP32 两个后端的结果和耗时。</li>"
        "<li><b>量化推理</b>：对比 FP32 与 INT8 模型的结果一致性、置信度与速度。</li>"
        "<li><b>数据中心</b>：查看操作日志、标注/训练/量化/推理记录（数据保存在 MySQL 数据库 mineral_workbench）。</li>"
        "</ol>"
        "<p>账号：admin / admin123（系统管理员，全部功能）；researcher / 123456（科研人员，标注/推理/数据中心）。</p>"));
    box.exec();
}

void MainWindow::showAbout()
{
    QMessageBox::about(
        this, QStringLiteral("关于 矿物识别工作台"),
        QStringLiteral(
            "<h3>矿物识别工作台 V2.0</h3>"
            "<p>基于 Qt 6 (C++) 与 YOLO26 的 7 类矿物图像分类桌面应用</p>"
            "<p><b>功能模块：</b>图像标注 · 训练监控 · 实时推理 · 模型量化 · 量化推理 · 数据中心</p>"
            "<p><b>技术栈：</b>Qt 6.8.2 / C++17 / MySQL 8.0 / Python 3.11 / PyTorch / Ultralytics YOLO26 / ONNX Runtime</p>"
            "<p><b>跨语言调用：</b>C++ 通过 QProcess 子进程 + JSON 行协议调用 Python 训练、量化与推理脚本</p>"
            "<p>版权所有 © 2026 中国计量大学 信息工程学院 · 矿物识别项目组</p>"
            "<p>《工程案例》课程项目2　指导教师：周永霞、何灵敏</p>"));
}

void MainWindow::switchAccount()
{
    const auto ret = QMessageBox::question(this, QStringLiteral("切换账号"),
                                           QStringLiteral("将退出当前账号并重新打开登录界面，是否继续？"));
    if (ret != QMessageBox::Yes)
        return;
    Database::instance().log(m_user, QStringLiteral("认证"), QStringLiteral("退出登录"), QStringLiteral("切换账号"));
    saveSettings();
    QProcess::startDetached(QCoreApplication::applicationFilePath(), QStringList(), QDir::currentPath());
    close();
    qApp->quit();
}
