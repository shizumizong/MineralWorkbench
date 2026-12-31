#include "apppaths.h"
#include "database.h"
#include "labelpage.h"
#include "logindialog.h"
#include "mainwindow.h"
#include "recordspage.h"
#include "theme.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QPalette>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTabWidget>
#include <QTimer>

#include <cstdio>

namespace {

void applyTheme(QApplication &app)
{
    app.setApplicationName(QStringLiteral("MineralWorkbench"));
    app.setOrganizationName(QStringLiteral("MineralQt"));
    app.setFont(Theme::uiFont(10));

    QPalette pal = app.palette();
    pal.setColor(QPalette::Window, Theme::Bg);
    pal.setColor(QPalette::Base, Qt::white);
    pal.setColor(QPalette::Text, Theme::Text);
    pal.setColor(QPalette::WindowText, Theme::Text);
    pal.setColor(QPalette::ButtonText, Theme::Text);
    pal.setColor(QPalette::HighlightedText, Qt::white);
    app.setPalette(pal);

    app.setStyleSheet(QStringLiteral(R"(
        QTabWidget::pane { border: 1px solid %1; border-radius: 8px; background: %2; top: -1px; }
        QTabBar::tab { background: transparent; padding: 7px 16px; margin-right: 4px;
                       border: 1px solid transparent; border-top-left-radius: 8px;
                       border-top-right-radius: 8px; color: %3; }
        QTabBar::tab:selected { background: %2; border-color: %1; border-bottom-color: %2; color: %4; font-weight: 600; }
        QTabBar::tab:hover { color: %4; }
        QFrame#card { background: white; border: 1px solid %1; border-radius: 8px; }
        QPushButton { background: #FFFFFF; border: 1px solid %1; border-radius: 6px;
                      padding: 5px 14px; color: %4; }
        QPushButton:hover { border-color: %5; color: %5; }
        QPushButton:disabled { color: %6; background: #F3F4F6; }
        QPushButton#primary { background: %5; border-color: %5; color: white; font-weight: 600; }
        QPushButton#primary:hover { background: %7; border-color: %7; }
        QPushButton#primary:disabled { background: #A9BEEF; border-color: #A9BEEF; }
        QLineEdit, QSpinBox, QComboBox { background: white; border: 1px solid %1; border-radius: 6px;
                                        padding: 5px 8px; color: %4; }
        QLineEdit:focus, QSpinBox:focus, QComboBox:focus { border-color: %5; }
        QProgressBar { border: 1px solid %1; border-radius: 6px; background: #F3F4F6;
                       text-align: center; color: %4; height: 18px; }
        QProgressBar::chunk { background: %5; border-radius: 5px; }
        QTableWidget { background: white; border: 1px solid %1; border-radius: 8px;
                       gridline-color: #EEF1F5; color: %4; }
        QHeaderView::section { background: #F8FAFC; border: none; border-bottom: 1px solid %1;
                               padding: 6px; color: %3; font-weight: 600; }
        QStatusBar { color: %3; }
        QLabel, QCheckBox { color: %4; }
        QCheckBox::indicator { width:14px; height:14px; }
        QMenuBar { background: %2; color: %4; padding: 2px 4px; }
        QMenuBar::item:selected { background: #E8F0FE; border-radius: 4px; }
        QMenu { background: white; border: 1px solid %1; padding: 4px; }
        QMenu::item { padding: 5px 24px 5px 14px; }
        QMenu::item:selected { background: #E8F0FE; color: %5; }
        QToolBar { background: %2; border: none; border-bottom: 1px solid %1; spacing: 4px; padding: 3px 8px; }
        QToolBar QToolButton { padding: 4px 10px; border-radius: 5px; color: %4; }
        QToolBar QToolButton:hover { background: #E8F0FE; color: %5; }
    )")
                          .arg(Theme::Border.name(), QStringLiteral("#F5F6F8"), Theme::TextDim.name(),
                               Theme::Text.name(), Theme::Accent.name(), Theme::TextFaint.name(),
                               Theme::AccentDark.name()));
}

void waitMs(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

bool waitUntil(const std::function<bool()> &cond, int timeoutMs, int stepMs = 200)
{
    QElapsedTimer timer;
    timer.start();
    while (!cond()) {
        if (timer.elapsed() > timeoutMs)
            return false;
        waitMs(stepMs);
    }
    return true;
}

QString findSampleImage(const QString &root)
{
    QDir dir(QDir(root).filePath(QStringLiteral("datasets/label_samples")));
    const QStringList files = dir.entryList({QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"),
                                             QStringLiteral("*.png")}, QDir::Files, QDir::Name);
    if (!files.isEmpty())
        return dir.absoluteFilePath(files.first());
    return QString();
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    applyTheme(app);

    const QStringList args = app.arguments();
    QString shotDir;
    bool selftest = false;
    QString openPath;
    for (int i = 1; i < args.size(); ++i) {
        const QString a = args.at(i);
        if (a == QStringLiteral("--shot") && i + 1 < args.size())
            shotDir = args.at(++i);
        else if (a == QStringLiteral("--selftest"))
            selftest = true;
        else if (!a.startsWith(QStringLiteral("--")))
            openPath = a;
    }

    const QString root = AppPaths::projectRoot();
    QString err;
    if (!Database::instance().open(root, &err)) {
        QMessageBox::critical(nullptr, QStringLiteral("数据库初始化失败"), err);
        return 2;
    }

    // ---------- 正常交互模式：先登录，再进入主窗口 ----------
    if (shotDir.isEmpty() && !selftest) {
        LoginDialog dlg;
        if (dlg.exec() != QDialog::Accepted)
            return 0;
        MainWindow w(dlg.user());
        w.show();
        if (!openPath.isEmpty())
            w.openImage(openPath);
        return app.exec();
    }

    // ---------- 自动化模式（截图 / 自检） ----------
    const QString dataDir = QDir(root).filePath(QStringLiteral("data"));
    const QString shotPath = shotDir.isEmpty() ? QString() : QDir(shotDir).absolutePath();
    if (!shotPath.isEmpty() && !QDir().mkpath(shotPath)) {
        qWarning("cannot create shot dir %s", qPrintable(shotPath));
        return 4;
    }

    // 登录对话框截图
    if (!shotPath.isEmpty()) {
        LoginDialog dlg;
        dlg.show();
        waitMs(500);
        dlg.grab().save(QDir(shotPath).filePath(QStringLiteral("ui_00_login.png")));
        dlg.close();
    }

    DbUser admin;
    QString loginErr;
    if (!Database::instance().login(QStringLiteral("admin"), QStringLiteral("admin123"), &admin, &loginErr)) {
        qWarning("admin login failed: %s", qPrintable(loginErr));
        return 3;
    }

    QJsonObject result;
    result.insert(QStringLiteral("project_root"), root);
    result.insert(QStringLiteral("database"), Database::instance().databasePath());

    // 登录/RBAC 自检
    {
        DbUser bad;
        QString be;
        const bool wrongRejected = !Database::instance().login(QStringLiteral("admin"), QStringLiteral("wrong-pwd"), &bad, &be);
        DbUser researcher;
        QString re;
        const bool researcherOk = Database::instance().login(QStringLiteral("researcher"), QStringLiteral("123456"), &researcher, &re);
        result.insert(QStringLiteral("login_wrong_password_rejected"), wrongRejected);
        result.insert(QStringLiteral("researcher_login_ok"), researcherOk);
        result.insert(QStringLiteral("researcher_menus"), QJsonArray::fromStringList(researcher.menus));
        result.insert(QStringLiteral("admin_menus"), QJsonArray::fromStringList(admin.menus));
    }

    const int inferBefore = Database::instance().countOf(QStringLiteral("infer_record"));

    MainWindow w(admin);
    w.show();
    const QString sample = findSampleImage(root);
    if (!sample.isEmpty())
        w.openImage(sample);

    const bool ready = waitUntil([&]() { return w.isServiceReady(); }, 25000);
    // 首次推理需要加载 PyTorch / ONNX / INT8 三个模型，等记录真正写入数据库（最多 30 秒）
    const bool inferDone = waitUntil(
        [&]() { return Database::instance().countOf(QStringLiteral("infer_record")) > inferBefore; }, 30000, 300);
    waitMs(1500);   // 等其余后端也返回结果，界面刷新完整
    Q_UNUSED(ready)

    auto *tabs = w.findChild<QTabWidget *>();
    result.insert(QStringLiteral("service_ready"), ready && inferDone);
    result.insert(QStringLiteral("tab_count"), tabs ? tabs->count() : 0);
    result.insert(QStringLiteral("infer_records_before"), inferBefore);
    result.insert(QStringLiteral("infer_records_after"), Database::instance().countOf(QStringLiteral("infer_record")));
    result.insert(QStringLiteral("log_count"), Database::instance().countOf(QStringLiteral("operation_log")));
    result.insert(QStringLiteral("label_count"), Database::instance().countOf(QStringLiteral("label_record")));

    // 最近推理记录
    QJsonArray recent;
    {
        QSqlQuery q(QSqlDatabase::database(QStringLiteral("mineral_main")));
        if (q.exec(QStringLiteral("SELECT backend, pred_class, pred_prob, ms FROM infer_record ORDER BY infer_id DESC LIMIT 6"))) {
            while (q.next()) {
                QJsonObject o;
                o.insert(QStringLiteral("backend"), q.value(0).toString());
                o.insert(QStringLiteral("class"), q.value(1).toString());
                o.insert(QStringLiteral("prob"), q.value(2).toDouble());
                o.insert(QStringLiteral("ms"), q.value(3).toDouble());
                recent.append(o);
            }
        }
    }
    result.insert(QStringLiteral("recent_infer"), recent);

    // 逐页截图
    if (!shotPath.isEmpty() && tabs) {
        for (int i = 0; i < tabs->count(); ++i) {
            tabs->setCurrentIndex(i);
            const QString code = w.activePageCode();
            if (code == QStringLiteral("label")) {
                if (auto *lp = qobject_cast<LabelPage *>(tabs->widget(i))) {
                    lp->selectFirstUnlabeled();
                    waitMs(400);
                }
            }
            // 记录页切到具体页签再截一次真实数据
            waitMs(700);
            const QString name = QStringLiteral("ui_%1_%2.png").arg(i + 1, 2, 10, QLatin1Char('0')).arg(code);
            w.grab().save(QDir(shotPath).filePath(name));
        }
        // 数据中心单独切到“标注记录 / 训练记录 / 量化记录”页签再截
        if (auto *records = w.findChild<RecordsPage *>()) {
            tabs->setCurrentWidget(records);
            if (auto *inner = records->findChild<QTabWidget *>()) {
                const QStringList names{QStringLiteral("records_1_logs"), QStringLiteral("records_2_labels"),
                                        QStringLiteral("records_3_train"), QStringLiteral("records_4_quant"),
                                        QStringLiteral("records_5_infer")};
                for (int t = 0; t < inner->count() && t < names.size(); ++t) {
                    inner->setCurrentIndex(t);
                    waitMs(350);
                    w.grab().save(QDir(shotPath).filePath(names.at(t) + QStringLiteral(".png")));
                }
            }
        }
    }

    const bool inferOk = Database::instance().countOf(QStringLiteral("infer_record")) > inferBefore;
    result.insert(QStringLiteral("infer_logged"), inferOk);
    const bool pass = result.value(QStringLiteral("service_ready")).toBool()
                      && result.value(QStringLiteral("login_wrong_password_rejected")).toBool()
                      && result.value(QStringLiteral("researcher_login_ok")).toBool();
    result.insert(QStringLiteral("pass"), pass);

    const QByteArray json = QJsonDocument(result).toJson(QJsonDocument::Indented);
    if (!shotPath.isEmpty()) {
        QFile f(QDir(shotPath).filePath(QStringLiteral("selftest.json")));
        if (f.open(QIODevice::WriteOnly)) {
            f.write(json);
            f.close();
        }
    }
    printf("%s", json.constData());
    fflush(stdout);
    return pass ? 0 : 1;
}
