#include "database.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QVariant>

namespace {
const char *kConn = "mineral_main";
const char *kAdminConn = "mineral_admin";

QString nowText()
{
    return QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
}

QString envOr(const char *name, const QString &def)
{
    const QByteArray v = qgetenv(name);
    return v.isEmpty() ? def : QString::fromUtf8(v);
}
} // namespace

Database &Database::instance()
{
    static Database db;
    return db;
}

Database::Database(QObject *parent)
    : QObject(parent)
{
}

bool Database::isOpen() const
{
    return m_open;
}

QString Database::databasePath() const
{
    return m_dbPath;
}

bool Database::execScript(const QString &path, QString *err)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (err)
            *err = QStringLiteral("无法读取 SQL 脚本：%1").arg(path);
        return false;
    }
    const QString raw = QString::fromUtf8(f.readAll());
    f.close();

    // 去掉 "--" 注释行后按分号拆分
    QString cleaned;
    const QStringList lines = raw.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        const QString t = line.trimmed();
        if (t.startsWith(QStringLiteral("--")) || t.isEmpty())
            continue;
        cleaned += line + QLatin1Char('\n');
    }
    const QStringList stmts = cleaned.split(QLatin1Char(';'), Qt::SkipEmptyParts);

    QSqlDatabase db = QSqlDatabase::database(QLatin1String(kConn));
    for (const QString &s : stmts) {
        const QString stmt = s.trimmed();
        if (stmt.isEmpty())
            continue;
        QSqlQuery q(db);
        if (!q.exec(stmt)) {
            if (err)
                *err = QStringLiteral("SQL 执行失败：%1\n语句：%2").arg(q.lastError().text(), stmt.left(120));
            return false;
        }
    }
    return true;
}

bool Database::open(const QString &projectRoot, QString *err)
{
    if (m_open)
        return true;
    m_root = projectRoot;

    // MySQL 连接参数：默认连接本机 3306 的 mineral_workbench 库，可用环境变量覆盖
    const QString host = envOr("MINERAL_DB_HOST", QStringLiteral("127.0.0.1"));
    const int port = envOr("MINERAL_DB_PORT", QStringLiteral("3306")).toInt();
    const QString user = envOr("MINERAL_DB_USER", QStringLiteral("root"));
    const QString pass = envOr("MINERAL_DB_PASSWORD", QStringLiteral("123456"));
    const QString dbName = envOr("MINERAL_DB_NAME", QStringLiteral("mineral_workbench"));
    m_dbPath = QStringLiteral("mysql://%1:%2/%3").arg(host).arg(port).arg(dbName);

    auto configure = [&](QSqlDatabase &d, const QString &name) {
        d.setHostName(host);
        d.setPort(port);
        d.setUserName(user);
        d.setPassword(pass);
        if (!name.isEmpty())
            d.setDatabaseName(name);
    };

    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QMYSQL"), QLatin1String(kConn));
        configure(db, dbName);
        if (!db.open()) {
            const QString firstErr = db.lastError().text();
            db.close();
            // 目标库可能尚未创建：先不指定库名连接，执行 CREATE DATABASE IF NOT EXISTS
            {
                QSqlDatabase admin = QSqlDatabase::addDatabase(QStringLiteral("QMYSQL"), QLatin1String(kAdminConn));
                configure(admin, QString());
                if (admin.open()) {
                    QSqlQuery cq(admin);
                    cq.exec(QStringLiteral(
                        "CREATE DATABASE IF NOT EXISTS `%1` DEFAULT CHARACTER SET utf8mb4 COLLATE utf8mb4_general_ci")
                                .arg(dbName));
                    admin.close();
                }
                QSqlDatabase::removeDatabase(QLatin1String(kAdminConn));
            }
            if (!db.open()) {
                m_lastError = QStringLiteral("无法连接 MySQL（%1）：%2").arg(m_dbPath, firstErr + " / " + db.lastError().text());
                if (err)
                    *err = m_lastError;
                QSqlDatabase::removeDatabase(QLatin1String(kConn));
                return false;
            }
        }

        QSqlQuery q(db);
        bool hasUserTable = false;
        if (q.exec(QStringLiteral("SELECT COUNT(*) FROM information_schema.tables "
                                  "WHERE table_schema = DATABASE() AND table_name = 'sys_user'"))
            && q.next())
            hasUserTable = q.value(0).toInt() > 0;

        if (!hasUserTable) {
            QString e;
            if (!execScript(QDir(m_root).filePath(QStringLiteral("sql/schema.sql")), &e)
                || !execScript(QDir(m_root).filePath(QStringLiteral("sql/seed.sql")), &e)) {
                m_lastError = e;
                if (err)
                    *err = e;
                return false;
            }
        }
    }
    m_open = true;
    return true;
}

QString Database::hashPassword(const QString &plain)
{
    return QString::fromLatin1(
        QCryptographicHash::hash((QStringLiteral("mineral:") + plain).toUtf8(), QCryptographicHash::Sha256).toHex());
}

QStringList Database::menusForRole(int roleId) const
{
    QStringList menus;
    QSqlQuery q(QSqlDatabase::database(QLatin1String(kConn)));
    q.prepare(QStringLiteral(
        "SELECT m.menu_code FROM sys_menu m JOIN sys_role_menu rm ON rm.menu_id = m.menu_id "
        "WHERE rm.role_id = ? AND m.visible = 1 ORDER BY m.order_no"));
    q.addBindValue(roleId);
    if (q.exec()) {
        while (q.next())
            menus << q.value(0).toString();
    }
    return menus;
}

bool Database::login(const QString &username, const QString &password, DbUser *out, QString *err)
{
    if (!m_open) {
        if (err)
            *err = QStringLiteral("数据库尚未初始化");
        return false;
    }
    const QString uname = username.trimmed();
    if (uname.isEmpty() || password.isEmpty()) {
        if (err)
            *err = QStringLiteral("请输入用户名和密码");
        return false;
    }
    QSqlQuery q(QSqlDatabase::database(QLatin1String(kConn)));
    q.prepare(QStringLiteral(
        "SELECT u.user_id, u.username, u.real_name, u.password_hash, u.role_id, u.status, "
        "       r.role_code, r.role_name "
        "FROM sys_user u JOIN sys_role r ON r.role_id = u.role_id WHERE u.username = ?"));
    q.addBindValue(uname);
    if (!q.exec() || !q.next()) {
        if (err)
            *err = QStringLiteral("用户名不存在");
        return false;
    }
    if (q.value(5).toInt() != 1) {
        if (err)
            *err = QStringLiteral("账号已停用，请联系管理员");
        return false;
    }
    if (q.value(3).toString() != hashPassword(password)) {
        if (err)
            *err = QStringLiteral("密码错误，请重新输入");
        return false;
    }

    DbUser u;
    u.id = q.value(0).toInt();
    u.username = q.value(1).toString();
    u.realName = q.value(2).toString();
    const int roleId = q.value(4).toInt();
    u.roleCode = q.value(6).toString();
    u.roleName = q.value(7).toString();
    u.menus = menusForRole(roleId);
    if (out)
        *out = u;

    QSqlQuery up(QSqlDatabase::database(QLatin1String(kConn)));
    up.prepare(QStringLiteral("UPDATE sys_user SET last_login = ? WHERE user_id = ?"));
    up.addBindValue(nowText());
    up.addBindValue(u.id);
    up.exec();
    return true;
}

bool Database::changePassword(int userId, const QString &oldPwd, const QString &newPwd, QString *err)
{
    if (newPwd.size() < 6) {
        if (err)
            *err = QStringLiteral("新密码长度不能少于 6 位");
        return false;
    }
    QSqlQuery q(QSqlDatabase::database(QLatin1String(kConn)));
    q.prepare(QStringLiteral("SELECT password_hash FROM sys_user WHERE user_id = ?"));
    q.addBindValue(userId);
    if (!q.exec() || !q.next()) {
        if (err)
            *err = QStringLiteral("用户不存在");
        return false;
    }
    if (q.value(0).toString() != hashPassword(oldPwd)) {
        if (err)
            *err = QStringLiteral("原密码不正确");
        return false;
    }
    QSqlQuery up(QSqlDatabase::database(QLatin1String(kConn)));
    up.prepare(QStringLiteral("UPDATE sys_user SET password_hash = ? WHERE user_id = ?"));
    up.addBindValue(hashPassword(newPwd));
    up.addBindValue(userId);
    if (!up.exec()) {
        if (err)
            *err = up.lastError().text();
        return false;
    }
    return true;
}

void Database::log(const DbUser &user, const QString &module, const QString &action,
                   const QString &detail, const QString &result)
{
    if (!m_open)
        return;
    QSqlQuery q(QSqlDatabase::database(QLatin1String(kConn)));
    q.prepare(QStringLiteral(
        "INSERT INTO operation_log(user_id, username, module, action, detail, result, create_time) "
        "VALUES (?, ?, ?, ?, ?, ?, ?)"));
    if (user.isValid())
        q.addBindValue(user.id);
    else
        q.addBindValue(QVariant(QMetaType(QMetaType::Int)));
    q.addBindValue(user.username.isEmpty() ? QStringLiteral("system") : user.username);
    q.addBindValue(module);
    q.addBindValue(action);
    q.addBindValue(detail);
    q.addBindValue(result);
    q.addBindValue(nowText());
    q.exec();
    emit recordChanged();
}

bool Database::saveLabel(const QString &imagePath, const QString &className, const QString &annotator,
                         const QString &note, bool exported, QString *err)
{
    QSqlQuery q(QSqlDatabase::database(QLatin1String(kConn)));
    q.prepare(QStringLiteral(
        "INSERT INTO label_record(image_path, image_name, class_name, annotator, exported, note, create_time, update_time) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?) "
        "ON DUPLICATE KEY UPDATE class_name = VALUES(class_name), "
        "annotator = VALUES(annotator), exported = VALUES(exported), note = VALUES(note), "
        "update_time = VALUES(update_time)"));
    const QString now = nowText();
    const QString clean = QDir::cleanPath(imagePath);
    q.addBindValue(clean);
    q.addBindValue(QFileInfo(clean).fileName());
    q.addBindValue(className);
    q.addBindValue(annotator);
    q.addBindValue(exported ? 1 : 0);
    q.addBindValue(note);
    q.addBindValue(now);
    q.addBindValue(now);
    if (!q.exec()) {
        if (err)
            *err = q.lastError().text();
        return false;
    }
    emit recordChanged();
    return true;
}

void Database::markLabelExported(const QString &imagePath, bool exported)
{
    QSqlQuery q(QSqlDatabase::database(QLatin1String(kConn)));
    q.prepare(QStringLiteral("UPDATE label_record SET exported = ?, update_time = ? WHERE image_path = ?"));
    q.addBindValue(exported ? 1 : 0);
    q.addBindValue(nowText());
    q.addBindValue(QDir::cleanPath(imagePath));
    q.exec();
    emit recordChanged();
}

QVector<QPair<QString, QString>> Database::labelsForDir(const QString &dir) const
{
    QVector<QPair<QString, QString>> out;
    if (!m_open)
        return out;
    QSqlQuery q(QSqlDatabase::database(QLatin1String(kConn)));
    if (!q.exec(QStringLiteral("SELECT image_path, class_name FROM label_record")))
        return out;
    while (q.next())
        out.append({QDir::cleanPath(q.value(0).toString()), q.value(1).toString()});
    return out;
}

int Database::addTrainStart(const QString &runName, const QString &model, int epochs, int batch,
                            int imgsz, const QString &device, const QString &op)
{
    QSqlQuery q(QSqlDatabase::database(QLatin1String(kConn)));
    q.prepare(QStringLiteral(
        "INSERT INTO train_record(run_name, model, epochs, batch, imgsz, device, status, operator, started_at) "
        "VALUES (?, ?, ?, ?, ?, ?, '运行中', ?, ?)"));
    q.addBindValue(runName);
    q.addBindValue(model);
    q.addBindValue(epochs);
    q.addBindValue(batch);
    q.addBindValue(imgsz);
    q.addBindValue(device);
    q.addBindValue(op);
    q.addBindValue(nowText());
    if (!q.exec())
        return -1;
    emit recordChanged();
    return q.lastInsertId().toInt();
}

void Database::finishTrain(int trainId, const QString &status, double top1, const QString &bestWeight)
{
    if (trainId <= 0)
        return;
    QSqlQuery q(QSqlDatabase::database(QLatin1String(kConn)));
    q.prepare(QStringLiteral(
        "UPDATE train_record SET status = ?, top1 = ?, best_weight = ?, finished_at = ? WHERE train_id = ?"));
    q.addBindValue(status);
    if (top1 >= 0.0)
        q.addBindValue(top1);
    else
        q.addBindValue(QVariant(QMetaType(QMetaType::Double)));
    if (bestWeight.isEmpty())
        q.addBindValue(QVariant(QMetaType(QMetaType::QString)));
    else
        q.addBindValue(bestWeight);
    q.addBindValue(nowText());
    q.addBindValue(trainId);
    q.exec();
    emit recordChanged();
}

void Database::addQuantRecord(const QJsonObject &report, const QString &op)
{
    QSqlQuery q(QSqlDatabase::database(QLatin1String(kConn)));
    q.prepare(QStringLiteral(
        "INSERT INTO quant_record(weight, fp32_path, int8_path, fp32_mb, int8_mb, acc_fp32, acc_int8, "
        "ms_fp32, ms_int8, samples, calib, imgsz, operator, create_time) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"));
    q.addBindValue(QFileInfo(report.value(QStringLiteral("weight")).toString()).fileName());
    q.addBindValue(report.value(QStringLiteral("fp32")).toString());
    q.addBindValue(report.value(QStringLiteral("int8")).toString());
    q.addBindValue(report.value(QStringLiteral("fp32_mb")).toDouble());
    q.addBindValue(report.value(QStringLiteral("int8_mb")).toDouble());
    q.addBindValue(report.value(QStringLiteral("acc_fp32")).toDouble());
    q.addBindValue(report.value(QStringLiteral("acc_int8")).toDouble());
    q.addBindValue(report.value(QStringLiteral("ms_fp32")).toDouble());
    q.addBindValue(report.value(QStringLiteral("ms_int8")).toDouble());
    q.addBindValue(report.value(QStringLiteral("samples")).toInt());
    q.addBindValue(report.value(QStringLiteral("calib")).toInt());
    q.addBindValue(report.value(QStringLiteral("imgsz")).toInt());
    q.addBindValue(op);
    q.addBindValue(nowText());
    if (q.exec())
        emit recordChanged();
}

void Database::addInferRecord(const QString &imagePath, const QString &backend, const QString &cls,
                              double prob, double ms, const QString &op)
{
    QSqlQuery q(QSqlDatabase::database(QLatin1String(kConn)));
    q.prepare(QStringLiteral(
        "INSERT INTO infer_record(image_path, backend, pred_class, pred_prob, ms, operator, create_time) "
        "VALUES (?, ?, ?, ?, ?, ?, ?)"));
    q.addBindValue(QDir::toNativeSeparators(imagePath));
    q.addBindValue(backend);
    q.addBindValue(cls);
    q.addBindValue(prob);
    q.addBindValue(ms);
    q.addBindValue(op);
    q.addBindValue(nowText());
    if (q.exec())
        emit recordChanged();
}

Database::Table Database::runQuery(const QString &sql, const QStringList &headers) const
{
    Table t;
    t.headers = headers;
    if (!m_open)
        return t;
    QSqlQuery q(QSqlDatabase::database(QLatin1String(kConn)));
    if (!q.exec(sql))
        return t;
    const int cols = q.record().count();
    while (q.next()) {
        QStringList row;
        for (int i = 0; i < cols; ++i)
            row << q.value(i).toString();
        t.rows.append(row);
    }
    return t;
}

Database::Table Database::queryLogs(int limit) const
{
    return runQuery(QStringLiteral(
                        "SELECT log_id, username, module, action, detail, result, create_time "
                        "FROM operation_log ORDER BY log_id DESC LIMIT %1").arg(limit),
                    {QStringLiteral("ID"), QStringLiteral("操作人"), QStringLiteral("模块"),
                     QStringLiteral("动作"), QStringLiteral("详情"), QStringLiteral("结果"),
                     QStringLiteral("时间")});
}

Database::Table Database::queryLabels() const
{
    return runQuery(QStringLiteral(
                        "SELECT label_id, image_name, class_name, annotator, "
                        "CASE exported WHEN 1 THEN '已导出' ELSE '未导出' END, note, update_time "
                        "FROM label_record ORDER BY label_id DESC"),
                    {QStringLiteral("ID"), QStringLiteral("图片"), QStringLiteral("类别"),
                     QStringLiteral("标注人"), QStringLiteral("导出状态"), QStringLiteral("备注"),
                     QStringLiteral("标注时间")});
}

Database::Table Database::queryTrains() const
{
    return runQuery(QStringLiteral(
                        "SELECT train_id, run_name, model, epochs, batch, imgsz, device, status, "
                        "CASE WHEN top1 IS NULL THEN '-' ELSE CONCAT(FORMAT(top1 * 100, 2), '%') END, "
                        "operator, started_at, COALESCE(finished_at, '-') "
                        "FROM train_record ORDER BY train_id DESC"),
                    {QStringLiteral("ID"), QStringLiteral("任务名"), QStringLiteral("模型"),
                     QStringLiteral("轮数"), QStringLiteral("批大小"), QStringLiteral("输入尺寸"),
                     QStringLiteral("设备"), QStringLiteral("状态"), QStringLiteral("Top-1"),
                     QStringLiteral("操作人"), QStringLiteral("开始时间"), QStringLiteral("结束时间")});
}

Database::Table Database::queryQuants() const
{
    return runQuery(QStringLiteral(
                        "SELECT quant_id, weight, CONCAT(FORMAT(fp32_mb, 2), ' MB'), CONCAT(FORMAT(int8_mb, 2), ' MB'), "
                        "CONCAT(FORMAT(acc_fp32 * 100, 2), '%'), CONCAT(FORMAT(acc_int8 * 100, 2), '%'), "
                        "CONCAT(FORMAT(ms_fp32, 1), ' ms'), CONCAT(FORMAT(ms_int8, 1), ' ms'), samples, operator, create_time "
                        "FROM quant_record ORDER BY quant_id DESC"),
                    {QStringLiteral("ID"), QStringLiteral("权重"), QStringLiteral("FP32 体积"),
                     QStringLiteral("INT8 体积"), QStringLiteral("FP32 准确率"), QStringLiteral("INT8 准确率"),
                     QStringLiteral("FP32 耗时"), QStringLiteral("INT8 耗时"), QStringLiteral("对比样本数"),
                     QStringLiteral("操作人"), QStringLiteral("时间")});
}

Database::Table Database::queryInfers(int limit) const
{
    return runQuery(QStringLiteral(
                        "SELECT infer_id, image_path, backend, pred_class, CONCAT(FORMAT(pred_prob * 100, 2), '%'), "
                        "CONCAT(FORMAT(ms, 1), ' ms'), operator, create_time "
                        "FROM infer_record ORDER BY infer_id DESC LIMIT %1").arg(limit),
                    {QStringLiteral("ID"), QStringLiteral("图片"), QStringLiteral("后端"),
                     QStringLiteral("预测类别"), QStringLiteral("置信度"), QStringLiteral("耗时"),
                     QStringLiteral("操作人"), QStringLiteral("时间")});
}

int Database::countOf(const QString &table) const
{
    static const QStringList allowed{QStringLiteral("operation_log"), QStringLiteral("label_record"),
                                     QStringLiteral("train_record"), QStringLiteral("quant_record"),
                                     QStringLiteral("infer_record")};
    if (!m_open || !allowed.contains(table))
        return 0;
    QSqlQuery q(QSqlDatabase::database(QLatin1String(kConn)));
    if (q.exec(QStringLiteral("SELECT count(*) FROM %1").arg(table)) && q.next())
        return q.value(0).toInt();
    return 0;
}
