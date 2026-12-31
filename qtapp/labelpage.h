// 标注工具页：对未标注矿物图片逐张查看并打上 7 类类别标签，保存到数据库 / labels.csv 并可同步训练集
#pragma once

#include "database.h"

#include <QHash>
#include <QPixmap>
#include <QStringList>
#include <QVector>
#include <QWidget>

class QButtonGroup;
class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;

class LabelPage : public QWidget
{
    Q_OBJECT
public:
    explicit LabelPage(const DbUser &user, QWidget *parent = nullptr);

    void setProjectRoot(const QString &root);
    void setPython(const QString &python);
    void openDirectory(const QString &dir);
    void chooseDirectory();
    void selectFirstUnlabeled();

    QString currentClass() const;
    bool hasCurrentImage() const { return !m_current.isEmpty(); }

    static QStringList classNames();
    static QString classTitle(int index);

signals:
    void statusMessage(const QString &message);

protected:
    void resizeEvent(QResizeEvent *event) override;

private slots:
    void reloadDir();
    void onRowChanged(int row);
    void saveCurrent();
    void prevImage();
    void nextImage();
    void launchLabelme();

private:
    void scanDirectory();
    void rebuildList();
    void showCurrent();
    void updateStats();
    void rescalePreview();
    void selectClassByIndex(int index);
    void clearClassSelection();
    void markItem(const QString &path, const QString &className);

    DbUser m_user;
    QString m_root;
    QString m_dir;
    QString m_python;
    QString m_current;

    QLineEdit *m_dirEdit = nullptr;
    QPushButton *m_pick = nullptr;
    QPushButton *m_refresh = nullptr;
    QPushButton *m_labelme = nullptr;
    QListWidget *m_list = nullptr;
    QLabel *m_preview = nullptr;
    QLabel *m_fileInfo = nullptr;
    QLabel *m_classHint = nullptr;
    QLabel *m_stats = nullptr;
    QLabel *m_savedHint = nullptr;
    QCheckBox *m_onlyUnlabeled = nullptr;
    QCheckBox *m_autoNext = nullptr;
    QCheckBox *m_exportTrain = nullptr;
    QLineEdit *m_note = nullptr;
    QButtonGroup *m_group = nullptr;
    QVector<QPushButton *> m_classBtns;

    QStringList m_files;                 // 当前目录下所有图片（绝对路径）
    QHash<QString, QString> m_labels;    // 绝对路径 -> 类别
    QPixmap m_pix;
    bool m_updating = false;
};
