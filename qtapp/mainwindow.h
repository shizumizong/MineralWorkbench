// 主窗口：菜单栏 / 工具栏 / 状态栏 + 按角色授权显示的功能页
#pragma once

#include "database.h"

#include <QHash>
#include <QMainWindow>
#include <QString>

#include <functional>

class InferPage;
class LabelPage;
class QuantPage;
class RecordsPage;
class ServiceHub;
class TrainPage;
class QAction;
class QLabel;
class QLineEdit;
class QTabWidget;
class QToolBar;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(const DbUser &user, QWidget *parent = nullptr);
    ~MainWindow() override;

    /// 启动时若传入图片路径，直接切到推理页展示
    void openImage(const QString &path);
    bool isServiceReady() const;
    void refreshRecords();
    void openAnnotationDirectory(const QString &dir);
    QString activePageCode() const;

private slots:
    void browseRoot();
    void browsePython();
    void applySettings();
    void onQuantized(const QString &fp32Path, const QString &int8Path);
    void onQuantReported(const QJsonObject &report);
    void onInference(const QString &image, const QString &backend, const QString &cls,
                     double prob, double ms);
    void onTrainingStarted(const QString &name, const QString &model, int epochs,
                           int batch, int imgsz, const QString &device);
    void onTrainingFinished(const QString &name, const QString &bestPath,
                            double top1, const QString &status);
    void chooseImage();
    void chooseAnnotationDir();
    void changePassword();
    void showManual();
    void showAbout();
    void switchAccount();

private:
    void buildUi();
    void buildMenus();
    void buildStatusBar();
    void addPageTabs();
    QAction *makeAction(const QString &text, const QKeySequence &shortcut,
                        const QString &menuCode, const std::function<void()> &slot);
    void loadSettings();
    void saveSettings();
    void updateStatusBadge(const QString &text);
    QString detectProjectRoot() const;
    QString detectPython() const;

    DbUser m_user;
    ServiceHub *m_hub = nullptr;
    QTabWidget *m_tabs = nullptr;
    TrainPage *m_trainPage = nullptr;
    LabelPage *m_labelPage = nullptr;
    InferPage *m_inferPage = nullptr;
    QuantPage *m_quantPage = nullptr;
    InferPage *m_int8Page = nullptr;
    RecordsPage *m_recordsPage = nullptr;
    QToolBar *m_toolBar = nullptr;

    QHash<QString, QWidget *> m_pageByCode;
    QHash<QString, QAction *> m_pageActions;

    QLineEdit *m_rootEdit = nullptr;
    QLineEdit *m_pythonEdit = nullptr;
    QLabel *m_statusBadge = nullptr;
    QLabel *m_classLabel = nullptr;
    QLabel *m_userLabel = nullptr;

    int m_trainId = -1;
    QString m_trainName;
};
