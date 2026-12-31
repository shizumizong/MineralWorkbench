#include "pyworker.h"

#include <QDebug>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>

namespace {
// 去掉 ultralytics / tqdm 输出里的 ANSI 颜色控制符
QString stripAnsi(const QString &in)
{
    static const QRegularExpression re(QStringLiteral("\x1B\\[[0-9;?]*[ -/]*[@-~]"));
    QString s = in;
    s.remove(re);
    return s;
}
} // namespace

PyWorker::PyWorker(QObject *parent)
    : QObject(parent)
{
}

PyWorker::~PyWorker()
{
    if (m_proc) {
        m_proc->disconnect(this);
        if (m_proc->state() != QProcess::NotRunning) {
            m_proc->kill();
            m_proc->waitForFinished(1000);
        }
    }
}

bool PyWorker::isRunning() const
{
    return m_proc && m_proc->state() != QProcess::NotRunning;
}

bool PyWorker::start(const QStringList &args)
{
    if (isRunning())
        return true;

    if (m_program.isEmpty() || !QFileInfo::exists(m_program)) {
        emit failed(QStringLiteral("找不到 Python 解释器：%1").arg(m_program));
        return false;
    }

    if (m_proc) {
        m_proc->deleteLater();
        m_proc = nullptr;
    }

    m_buffer.clear();
    m_stopping = false;
    m_proc = new QProcess(this);
    m_proc->setProgram(m_program);
    m_proc->setArguments(args);
    if (!m_workDir.isEmpty())
        m_proc->setWorkingDirectory(m_workDir);
    m_proc->setProcessChannelMode(QProcess::MergedChannels);

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("PYTHONIOENCODING"), QStringLiteral("utf-8"));
    env.insert(QStringLiteral("PYTHONUTF8"), QStringLiteral("1"));
    env.insert(QStringLiteral("PYTHONUNBUFFERED"), QStringLiteral("1"));
    m_proc->setProcessEnvironment(env);

    connect(m_proc, &QProcess::readyRead, this, &PyWorker::onReadyRead);
    connect(m_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &PyWorker::onFinished);
    connect(m_proc, &QProcess::errorOccurred, this, &PyWorker::onErrorOccurred);

    emit logLine(QStringLiteral("[启动] %1 %2").arg(m_program, args.join(QLatin1Char(' '))));
    m_proc->start();
    if (!m_proc->waitForStarted(5000)) {
        emit failed(QStringLiteral("Python 进程启动失败：%1").arg(m_proc->errorString()));
        return false;
    }
    emit started();
    return true;
}

void PyWorker::send(const QJsonObject &obj)
{
    if (!isRunning())
        return;
    QByteArray line = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    line.append('\n');
    m_proc->write(line);
    m_proc->waitForBytesWritten(200);
}

void PyWorker::request(const QJsonObject &obj,
                       std::function<void(const QJsonObject &)> callback)
{
    QJsonObject o = obj;
    const int id = m_nextId++;
    o.insert(QStringLiteral("id"), id);
    if (callback)
        m_pending.insert(id, std::move(callback));
    send(o);
}

void PyWorker::onReadyRead()
{
    if (!m_proc)
        return;
    m_buffer += QString::fromUtf8(m_proc->readAll());
    int idx;
    while ((idx = m_buffer.indexOf(QLatin1Char('\n'))) >= 0) {
        QString line = m_buffer.left(idx);
        m_buffer.remove(0, idx + 1);
        handleLine(line);
    }
}

void PyWorker::handleLine(const QString &raw)
{
    // Windows 行尾是 \r\n，切分后行尾会残留 \r，必须先去掉，
    // 否则 tqdm 那种"用 \r 覆盖同一行"的处理会把整行截成空串。
    QString line = raw;
    if (line.endsWith(QLatin1Char('\r')))
        line.chop(1);
    const int cr = line.lastIndexOf(QLatin1Char('\r'));
    if (cr >= 0)
        line = line.mid(cr + 1);
    line = stripAnsi(line);
    if (line.trimmed().isEmpty())
        return;

    if (line.startsWith(QStringLiteral("@@"))) {
        QJsonParseError err{};
        const QJsonDocument doc = QJsonDocument::fromJson(line.mid(2).toUtf8(), &err);
        if (err.error == QJsonParseError::NoError && doc.isObject()) {
            const QJsonObject obj = doc.object();
            const QJsonValue idVal = obj.value(QStringLiteral("id"));
            if (idVal.isDouble()) {
                const int id = idVal.toInt();
                auto it = m_pending.find(id);
                if (it != m_pending.end()) {
                    auto cb = it.value();
                    m_pending.erase(it);
                    if (cb)
                        cb(obj);
                    return;
                }
            }
            emit jsonEvent(obj);
            return;
        }
    }
    emit logLine(line);
}

void PyWorker::onFinished(int code, QProcess::ExitStatus status)
{
    failPending(QStringLiteral("进程已结束"));
    if (!m_stopping)
        emit finished(code);
    Q_UNUSED(status)
}

void PyWorker::onErrorOccurred(QProcess::ProcessError error)
{
    if (error == QProcess::FailedToStart)
        emit failed(QStringLiteral("无法启动 Python：%1").arg(m_proc->errorString()));
}

void PyWorker::failPending(const QString &reason)
{
    if (m_pending.isEmpty())
        return;
    auto pending = m_pending;
    m_pending.clear();
    for (auto &cb : pending) {
        if (cb) {
            QJsonObject o;
            o.insert(QStringLiteral("t"), QStringLiteral("error"));
            o.insert(QStringLiteral("msg"), reason);
            cb(o);
        }
    }
}

void PyWorker::stop(int graceMs)
{
    if (!isRunning())
        return;
    m_stopping = true;
    m_proc->terminate();
    if (!m_proc->waitForFinished(graceMs)) {
        m_proc->kill();
        m_proc->waitForFinished(1500);
    }
    m_stopping = false;
}
