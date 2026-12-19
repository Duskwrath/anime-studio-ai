#include "jobs.h"
#include "domain/project.h"
#include <QTimer>
#include <QDateTime>
#include <QFileInfo>
#include <QRegularExpression>
#include <QDir>
#include <QtConcurrent>
namespace Studio
{
JobManager::JobManager(QObject *parent) : QObject(parent)
{
    m_process.setProcessChannelMode(QProcess::MergedChannels);
    connect(&m_process, &QProcess::readyRead, this,
            [this]
            {
                auto text = QString::fromUtf8(m_process.readAll());
                m_log = (m_log + text).right(100000);
                emit log(text);
                static const QRegularExpression percent(R"((\d{1,3}(?:\.\d+)?)\s*%)");
                auto matches = percent.globalMatch(text);
                while (matches.hasNext())
                    m_progress = qBound(0, qRound(matches.next().captured(1).toDouble()), 99);
                if (m_running && m_elapsed.isValid() && m_elapsed.elapsed() - m_lastUpdate >= 1000)
                {
                    m_lastUpdate = m_elapsed.elapsed();
                    publish("Running");
                }
            });
    connect(&m_process, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError error)
            {
                if (error == QProcess::FailedToStart && m_running)
                    finish("Failed", m_process.errorString());
            });
    connect(&m_process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this](int code, QProcess::ExitStatus status)
            {
                if (!m_running)
                    return;
                if (m_cancelled)
                {
                    finish(m_timedOut ? "Failed" : "Cancelled",
                           m_timedOut ? tr("Engine exceeded the job timeout.") : QString{});
                    return;
                }
                if (code || status != QProcess::NormalExit)
                {
                    finish("Failed", tr("Engine exited with code %1. %2").arg(code).arg(m_log.right(500)));
                    return;
                }
                publish("Verifying");
                const auto verify = m_current.verify;
                const auto output = m_current.output;
                m_verifyWatcher.setFuture(QtConcurrent::run(
                    [verify, output]
                    {
                        return verify ? verify(output)
                                      : (QFileInfo(output).size() > 0 ? QString{}
                                                                      : QObject::tr("No output produced."));
                    }));
            });
    connect(&m_verifyWatcher, &QFutureWatcher<QString>::finished, this,
            [this]
            {
                if (!m_running)
                    return;
                if (m_cancelled)
                {
                    finish("Cancelled");
                    return;
                }
                const auto error = m_verifyWatcher.result();
                if (!error.isEmpty())
                {
                    finish("Failed", error);
                    return;
                }
                if (m_current.success)
                    m_current.success(m_current.output);
                finish("Succeeded");
            });
}
JobManager::~JobManager()
{
    if (m_process.state() != QProcess::NotRunning)
    {
        m_process.kill();
        m_process.waitForFinished(3000);
    }
    m_verifyWatcher.waitForFinished();
}
void JobManager::enqueue(JobRequest request)
{
    if (request.id.isEmpty())
        request.id = uid();
    m_history.insert(request.id, request);
    emit updated(QJsonObject{{"id", request.id},
                             {"name", request.name},
                             {"state", "Queued"},
                             {"parameters", request.parameters},
                             {"output", request.output}});
    m_pending.enqueue(std::move(request));
    startNext();
}
void JobManager::startNext()
{
    if (m_running || m_pending.isEmpty())
        return;
    m_current = m_pending.dequeue();
    m_running = true;
    m_cancelled = false;
    m_timedOut = false;
    m_log.clear();
    m_progress = -1;
    m_lastUpdate = 0;
    m_elapsed.restart();
    publish("Running");
    m_process.start(m_current.program, m_current.arguments);
    const auto id = m_current.id;
    // Long local diffusion runs are allowed up to six hours.
    QTimer::singleShot(6 * 60 * 60 * 1000, this,
                       [this, id]
                       {
                           if (m_running && m_current.id == id)
                           {
                               m_timedOut = true;
                               cancel(id);
                           }
                       });
}
void JobManager::publish(const QString &state, const QString &error)
{
    emit updated(
        QJsonObject{{"id", m_current.id},
                    {"name", m_current.name},
                    {"state", state},
                    {"error", error},
                    {"log", m_log},
                    {"output", m_current.output},
                    {"parameters", m_current.parameters},
                    {"progress", state == "Succeeded" ? 100 : m_progress},
                    {"elapsed_seconds", m_elapsed.isValid() ? double(m_elapsed.elapsed()) / 1000 : 0},
                    {"updated", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}});
}
void JobManager::finish(const QString &state, const QString &error)
{
    publish(state, error);
    m_running = false;
    QTimer::singleShot(0, this, &JobManager::startNext);
}
void JobManager::cancel(const QString &id)
{
    if (m_running && (id.isEmpty() || id == m_current.id))
    {
        m_cancelled = true;
        const auto current = m_current.id;
        m_process.terminate();
        QTimer::singleShot(3000, this,
                           [this, current]
                           {
                               if (m_running && m_current.id == current)
                                   m_process.kill();
                           });
        return;
    }
    for (qsizetype i = 0; i < m_pending.size(); ++i)
        if (m_pending[i].id == id)
        {
            auto j = m_pending.takeAt(i);
            emit updated(QJsonObject{
                {"id", j.id}, {"name", j.name}, {"state", "Cancelled"}, {"parameters", j.parameters}});
            return;
        }
}
void JobManager::retry(const QString &id)
{
    if (!m_history.contains(id))
        return;
    auto job = m_history.value(id);
    job.parameters["retry_of"] = id;
    job.id = uid();
    if (!job.parameters.value("resume_output").toBool() && !job.output.isEmpty())
    {
        auto old = job.output;
        job.output = QDir(QFileInfo(old).absolutePath())
                         .filePath("retry-" + job.id.left(8) + "-" + QFileInfo(old).fileName());
        for (auto &argument : job.arguments)
            if (argument == old)
                argument = job.output;
    }
    enqueue(job);
}
} // namespace Studio
