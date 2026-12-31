// 与 Python 进程通信的封装：按行读 stdout，识别 @@ 开头的 JSON 事件
#pragma once

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QStringList>

#include <functional>

class PyWorker : public QObject
{
    Q_OBJECT
public:
    explicit PyWorker(QObject *parent = nullptr);
    ~PyWorker() override;

    void setProgram(const QString &exe) { m_program = exe; }
    void setWorkingDir(const QString &dir) { m_workDir = dir; }

    bool start(const QStringList &args);
    void send(const QJsonObject &obj);

    /// 发送请求并等待带相同 id 的响应（仅常驻服务用）
    void request(const QJsonObject &obj,
                 std::function<void(const QJsonObject &)> callback);

    void stop(int graceMs = 2500);
    bool isRunning() const;
    QString program() const { return m_program; }

signals:
    void logLine(const QString &text);
    void jsonEvent(const QJsonObject &obj);
    void started();
    void finished(int code);
    void failed(const QString &message);

private slots:
    void onReadyRead();
    void onFinished(int code, QProcess::ExitStatus status);
    void onErrorOccurred(QProcess::ProcessError error);

private:
    void handleLine(const QString &line);
    void failPending(const QString &reason);

    QProcess *m_proc = nullptr;
    QString m_program;
    QString m_workDir;
    QString m_buffer;
    int m_nextId = 1;
    bool m_stopping = false;
    QHash<int, std::function<void(const QJsonObject &)>> m_pending;
};
