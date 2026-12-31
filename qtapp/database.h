// MySQL 数据访问层：认证/RBAC、操作日志、标注/训练/量化/推理记录
#pragma once

#include <QJsonObject>
#include <QObject>
#include <QSqlDatabase>
#include <QString>
#include <QStringList>
#include <QVector>

struct DbUser {
    int id = 0;
    QString username;
    QString realName;
    QString roleCode;
    QString roleName;
    QStringList menus;   // 该角色被授权的 menu_code 列表（按 order_no 排序）
    bool isValid() const { return id > 0; }
};

class Database : public QObject
{
    Q_OBJECT
public:
    struct Table {
        QStringList headers;
        QVector<QStringList> rows;
    };

    static Database &instance();

    bool open(const QString &projectRoot, QString *err = nullptr);
    bool isOpen() const;
    QString databasePath() const;

    // ---------- 认证与权限 ----------
    bool login(const QString &username, const QString &password, DbUser *out, QString *err);
    bool changePassword(int userId, const QString &oldPwd, const QString &newPwd, QString *err);
    static QString hashPassword(const QString &plain);
    QStringList menusForRole(int roleId) const;

    // ---------- 操作日志 ----------
    void log(const DbUser &user, const QString &module, const QString &action,
             const QString &detail, const QString &result = QStringLiteral("成功"));

    // ---------- 标注记录 ----------
    bool saveLabel(const QString &imagePath, const QString &className, const QString &annotator,
                   const QString &note, bool exported, QString *err = nullptr);
    void markLabelExported(const QString &imagePath, bool exported);
    QVector<QPair<QString, QString>> labelsForDir(const QString &dir) const;

    // ---------- 训练记录 ----------
    int addTrainStart(const QString &runName, const QString &model, int epochs, int batch,
                      int imgsz, const QString &device, const QString &op);
    void finishTrain(int trainId, const QString &status, double top1, const QString &bestWeight);

    // ---------- 量化记录 ----------
    void addQuantRecord(const QJsonObject &report, const QString &op);

    // ---------- 推理记录 ----------
    void addInferRecord(const QString &imagePath, const QString &backend, const QString &cls,
                        double prob, double ms, const QString &op);

    // ---------- 查询（数据中心页） ----------
    Table queryLogs(int limit = 200) const;
    Table queryLabels() const;
    Table queryTrains() const;
    Table queryQuants() const;
    Table queryInfers(int limit = 300) const;
    int countOf(const QString &table) const;

    QString lastError() const { return m_lastError; }

signals:
    void recordChanged();

private:
    explicit Database(QObject *parent = nullptr);
    bool execScript(const QString &path, QString *err);
    Table runQuery(const QString &sql, const QStringList &headers) const;

    QString m_root;
    QString m_dbPath;
    QString m_lastError;
    bool m_open = false;
};
