// 常驻推理服务的客户端：保证只有一个 qt_service.py 进程，供各页面共用
#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

class PyWorker;

class ServiceHub : public QObject
{
    Q_OBJECT
public:
    explicit ServiceHub(QObject *parent = nullptr);

    void configure(const QString &python, const QString &projectRoot);
    void ensureStarted();
    /// 量化产物被覆盖后调用：丢掉旧进程，下次推理重新拉起
    void restart();
    bool isReady() const { return m_ready; }

    void predict(const QString &backend, const QString &image,
                 std::function<void(const QJsonObject &)> callback, int top = 5);
    void warmup(const QString &backend);

signals:
    void logLine(const QString &text);
    void stateChanged(const QString &text);
    void ready(const QStringList &classes);

private:
    struct Pending {
        QString backend;
        QString image;
        int top = 5;
        std::function<void(const QJsonObject &)> cb;
    };

    void flushQueue();

    PyWorker *m_worker = nullptr;
    QString m_python;
    QString m_root;
    bool m_ready = false;
    bool m_starting = false;
    QVector<Pending> m_queue;
};
