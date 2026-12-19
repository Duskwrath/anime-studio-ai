#pragma once
#include <QObject>
#include <QAudioSource>
#include <QAudioDevice>
#include <QFile>
#include <memory>
namespace Studio
{
class PcmRecorder : public QObject
{
    Q_OBJECT
  public:
    explicit PcmRecorder(QObject *parent = nullptr);
    ~PcmRecorder() override;
    bool start(const QAudioDevice &device, const QString &file, QString *error);
    void stop();
    void togglePause();
    bool active() const
    {
        return bool(m_source);
    }
    bool paused() const
    {
        return m_paused;
    }
    qint64 durationMs() const;
  signals:
    void levelChanged(int percent);
    void durationChanged(qint64 milliseconds);
    void stateChanged(const QString &state);
    void completed(const QString &path);
    void failed(const QString &error);

  private:
    void consume();
    bool writeHeader();
    std::unique_ptr<QAudioSource> m_source;
    QIODevice *m_input = nullptr;
    QFile m_file;
    QAudioFormat m_format;
    qint64 m_bytes = 0;
    bool m_paused = false;
    bool m_failed = false;
};
} // namespace Studio
