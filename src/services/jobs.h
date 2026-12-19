#pragma once
#include <QObject>
#include <QProcess>
#include <QQueue>
#include <QJsonObject>
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <functional>
namespace Studio
{
struct JobRequest
{
    QString id, name, program, output;
    QStringList arguments;
    QJsonObject parameters;
    std::function<QString(const QString &)> verify;
    std::function<void(const QString &)> success;
};
class JobManager : public QObject
{
    Q_OBJECT
  public:
    explicit JobManager(QObject *parent = nullptr);
    ~JobManager() override;
    void enqueue(JobRequest request);
    bool busy() const
    {
        return m_running || !m_pending.isEmpty();
    }
    void cancel(const QString &id = {});
    void retry(const QString &id);
  signals:
    void updated(const QJsonObject &job);
    void log(const QString &message);

  private:
    void startNext();
    void finish(const QString &state, const QString &error = {});
    void publish(const QString &state, const QString &error = {});
    QProcess m_process;
    QFutureWatcher<QString> m_verifyWatcher;
    QQueue<JobRequest> m_pending;
    QHash<QString, JobRequest> m_history;
    JobRequest m_current;
    bool m_running = false, m_cancelled = false, m_timedOut = false;
    QString m_log;
    QElapsedTimer m_elapsed;
    qint64 m_lastUpdate = 0;
    int m_progress = -1;
};
} // namespace Studio
