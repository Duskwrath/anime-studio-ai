#include "pcmrecorder.h"
#include <QDataStream>
#include <QtEndian>
#include <QtMath>
#include <QTimer>
namespace Studio
{
PcmRecorder::PcmRecorder(QObject *parent) : QObject(parent) {}
PcmRecorder::~PcmRecorder()
{
    if (m_source)
    {
        m_source->stop();
        m_source.reset();
    }
    if (m_file.isOpen())
    {
        writeHeader();
        m_file.close();
    }
}
bool PcmRecorder::start(const QAudioDevice &device, const QString &file, QString *error)
{
    if (active() || device.isNull())
    {
        if (error)
            *error = tr("Select an available input device.");
        return false;
    }
    m_format.setSampleRate(48000);
    m_format.setChannelCount(1);
    m_format.setSampleFormat(QAudioFormat::Int16);
    if (!device.isFormatSupported(m_format))
    {
        m_format.setSampleRate(device.preferredFormat().sampleRate());
        m_format.setChannelCount(device.preferredFormat().channelCount());
        if (!device.isFormatSupported(m_format))
        {
            if (error)
                *error = tr("Input device does not support PCM 16-bit capture. Import a recording instead.");
            return false;
        }
    }
    m_file.setFileName(file);
    if (!m_file.open(QIODevice::ReadWrite | QIODevice::NewOnly))
    {
        if (error)
            *error = m_file.errorString();
        return false;
    }
    m_bytes = 0;
    m_paused = false;
    m_failed = false;
    if (!writeHeader() || !m_file.seek(44))
    {
        if (error)
            *error = m_file.errorString();
        m_file.close();
        return false;
    }
    m_source = std::make_unique<QAudioSource>(device, m_format);
    m_input = m_source->start();
    if (!m_input)
    {
        if (error)
            *error = tr("Audio capture could not start.");
        m_source.reset();
        m_file.close();
        return false;
    }
    connect(m_input, &QIODevice::readyRead, this, &PcmRecorder::consume);
    connect(m_source.get(), &QAudioSource::stateChanged, this,
            [this](QtAudio::State state)
            {
                if (state == QtAudio::StoppedState && m_source && m_source->error() != QtAudio::NoError)
                {
                    m_failed = true;
                    emit failed(tr("Audio input stopped unexpectedly."));
                    QTimer::singleShot(0, this, &PcmRecorder::stop);
                }
            });
    emit stateChanged(tr("Recording"));
    return true;
}
void PcmRecorder::consume()
{
    if (!m_input || !m_file.isOpen())
        return;
    auto bytes = m_input->readAll();
    if (bytes.isEmpty())
        return;
    if (m_bytes + bytes.size() > qint64(0xffffffff) - 36 || m_file.write(bytes) != bytes.size())
    {
        m_failed = true;
        emit failed(tr("Recording storage is full or WAV size limit reached."));
        QTimer::singleShot(0, this, &PcmRecorder::stop);
        return;
    }
    m_bytes += bytes.size();
    int peak = 0;
    for (qsizetype i = 0; i + 1 < bytes.size(); i += 2)
        peak = qMax(peak, qAbs(int(qFromLittleEndian<qint16>(bytes.constData() + i))));
    emit levelChanged(qMin(100, qRound(100.0 * peak / 32768)));
    emit durationChanged(durationMs());
}
qint64 PcmRecorder::durationMs() const
{
    return m_format.bytesPerFrame() > 0 && m_format.sampleRate() > 0
               ? m_bytes * 1000 / (qint64(m_format.bytesPerFrame()) * m_format.sampleRate())
               : 0;
}
void PcmRecorder::togglePause()
{
    if (!m_source)
        return;
    m_paused = !m_paused;
    if (m_paused)
    {
        consume();
        m_source->suspend();
        emit stateChanged(tr("Paused"));
        emit levelChanged(0);
    }
    else
    {
        m_source->resume();
        emit stateChanged(tr("Recording"));
    }
}
void PcmRecorder::stop()
{
    if (!m_source)
        return;
    consume();
    disconnect(m_input, nullptr, this, nullptr);
    disconnect(m_source.get(), nullptr, this, nullptr);
    m_source->stop();
    m_source.reset();
    m_input = nullptr;
    const auto path = m_file.fileName();
    const bool ok = writeHeader() && m_file.flush();
    m_file.close();
    emit levelChanged(0);
    emit stateChanged(tr("Ready"));
    if (!m_failed && ok && m_bytes > 0)
        emit completed(path);
    else if (!m_failed)
        emit failed(tr("No valid audio recording was captured."));
}
bool PcmRecorder::writeHeader()
{
    if (!m_file.seek(0))
        return false;
    QDataStream stream(&m_file);
    stream.setByteOrder(QDataStream::LittleEndian);
    stream.writeRawData("RIFF", 4);
    stream << quint32(36 + m_bytes);
    stream.writeRawData("WAVEfmt ", 8);
    stream << quint32(16) << quint16(1) << quint16(m_format.channelCount()) << quint32(m_format.sampleRate())
           << quint32(m_format.sampleRate() * m_format.channelCount() * 2)
           << quint16(m_format.channelCount() * 2) << quint16(16);
    stream.writeRawData("data", 4);
    stream << quint32(m_bytes);
    return stream.status() == QDataStream::Ok;
}
} // namespace Studio
