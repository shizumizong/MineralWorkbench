#include "servicehub.h"

#include "pyworker.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>

ServiceHub::ServiceHub(QObject *parent)
    : QObject(parent)
{
}

void ServiceHub::configure(const QString &python, const QString &projectRoot)
{
    const bool changed = (python != m_python || projectRoot != m_root);
    m_python = python;
    m_root = projectRoot;
    if (changed && m_worker && m_worker->isRunning()) {
        m_worker->stop();
        m_ready = false;
        m_starting = false;
    }
    if (changed && !m_ready && !m_queue.isEmpty())
        ensureStarted();
}

void ServiceHub::restart()
{
    m_queue.clear();
    m_ready = false;
    m_starting = false;
    if (m_worker && m_worker->isRunning())
        m_worker->stop(2000);
}

void ServiceHub::ensureStarted()
{
    if (m_ready || m_starting)
        return;

    const QString script = QDir(m_root).filePath(QStringLiteral("scripts/qt_service.py"));
    if (!QFileInfo::exists(script)) {
        emit logLine(QStringLiteral("[服务] 找不到 %1").arg(script));
        return;
    }

    if (!m_worker) {
        m_worker = new PyWorker(this);
        connect(m_worker, &PyWorker::logLine, this, &ServiceHub::logLine);
        connect(m_worker, &PyWorker::failed, this, [this](const QString &msg) {
            m_starting = false;
            m_ready = false;
            emit stateChanged(QStringLiteral("启动失败"));
            emit logLine(QStringLiteral("[服务] %1").arg(msg));
        });
        connect(m_worker, &PyWorker::finished, this, [this](int code) {
            m_starting = false;
            m_ready = false;
            emit stateChanged(QStringLiteral("未运行"));
            emit logLine(QStringLiteral("[服务] 进程退出，code=%1").arg(code));
        });
        connect(m_worker, &PyWorker::jsonEvent, this, [this](const QJsonObject &obj) {
            const QString t = obj.value(QStringLiteral("t")).toString();
            if (t == QStringLiteral("ready")) {
                m_ready = true;
                m_starting = false;
                QStringList classes;
                const QJsonArray arr = obj.value(QStringLiteral("classes")).toArray();
                for (const auto &v : arr)
                    classes << v.toString();
                emit stateChanged(QStringLiteral("就绪"));
                emit ready(classes);
                flushQueue();
            } else if (t == QStringLiteral("error")) {
                const QString msg = obj.value(QStringLiteral("msg")).toString();
                emit logLine(QStringLiteral("[服务错误] %1").arg(msg));
            }
        });
    }

    m_worker->setProgram(m_python);
    m_worker->setWorkingDir(m_root);
    const QStringList args{QStringLiteral("scripts/qt_service.py"),
                           QStringLiteral("--root"), m_root,
                           QStringLiteral("--device"), QStringLiteral("cpu")};
    m_starting = true;
    emit stateChanged(QStringLiteral("启动中…"));
    if (!m_worker->start(args))
        m_starting = false;
}

void ServiceHub::predict(const QString &backend, const QString &image,
                         std::function<void(const QJsonObject &)> callback, int top)
{
    if (!m_ready) {
        m_queue.append(Pending{backend, image, top, std::move(callback)});
        ensureStarted();
        return;
    }
    QJsonObject req;
    req.insert(QStringLiteral("cmd"), QStringLiteral("predict"));
    req.insert(QStringLiteral("backend"), backend);
    req.insert(QStringLiteral("image"), image);
    req.insert(QStringLiteral("top"), top);
    m_worker->request(req, std::move(callback));
}

void ServiceHub::warmup(const QString &backend)
{
    if (!m_ready)
        return;
    QJsonObject req;
    req.insert(QStringLiteral("cmd"), QStringLiteral("load"));
    req.insert(QStringLiteral("backend"), backend);
    m_worker->request(req, [this](const QJsonObject &r) {
        if (r.value(QStringLiteral("t")).toString() == QStringLiteral("loaded")) {
            emit logLine(QStringLiteral("[服务] 已加载 %1 模型，耗时 %2 ms")
                             .arg(r.value(QStringLiteral("backend")).toString())
                             .arg(r.value(QStringLiteral("ms")).toDouble(), 0, 'f', 0));
        }
    });
}

void ServiceHub::flushQueue()
{
    if (!m_ready || m_queue.isEmpty())
        return;
    const auto queue = m_queue;
    m_queue.clear();
    for (const auto &p : queue)
        predict(p.backend, p.image, p.cb, p.top);
}
