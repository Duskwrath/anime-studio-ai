#pragma once
#include <QWidget>
#include <QPainter>
#include <QMouseEvent>
#include <QJsonArray>
#include <QJsonObject>
#include <functional>
namespace Studio
{
class CueStrip : public QWidget
{
  public:
    explicit CueStrip(QWidget *parent = nullptr) : QWidget(parent)
    {
        setMinimumHeight(62);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }
    void setClip(QJsonObject clip, int fps)
    {
        m_clip = std::move(clip);
        m_fps = qMax(1, fps);
        update();
    }
    void setFrame(int frame)
    {
        m_frame = frame;
        update();
    }
    std::function<void(int)> seek;

  protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), QColor("#1c1f27"));
        const int length = m_clip.value("duration_frames").toInt(),
                  source = m_clip.value("source_in_frame").toInt();
        if (length <= 0)
        {
            p.setPen(QColor("#a9a8b4"));
            p.drawText(rect(), Qt::AlignCenter, tr("Mouth cues appear here after analysis"));
            return;
        }
        const double scale = double(width() - 12) / length;
        const auto pos = [&](int f) { return 6 + (f - source) * scale; };
        p.setPen(QColor("#858899"));
        for (int f = 0; f <= length; f += qMax(m_fps / 2, 1))
        {
            const int x = qRound(6 + f * scale);
            p.drawLine(x, 18, x, 24);
            if (f % qMax(m_fps, 1) == 0)
                p.drawText(QRect(x, 0, 60, 18), QString::number(double(f) / m_fps, 'f', 1) + "s");
        }
        const QHash<QString, QColor> colors{
            {"X", QColor("#555965")}, {"A", QColor("#8968c2")}, {"B", QColor("#7b73b7")},
            {"C", QColor("#8563b4")}, {"D", QColor("#5c82cb")}, {"E", QColor("#4e9f9f")},
            {"F", QColor("#4e8c99")}, {"G", QColor("#4c9aab")}, {"H", QColor("#6488c1")}};
        for (const auto &key : {"cues", "overrides"})
            for (const auto &value : m_clip.value(key).toArray())
            {
                const auto cue = value.toObject();
                int a = qMax(source, cue.value("start").toInt()),
                    b = qMin(source + length, cue.value("end").toInt());
                if (a >= b)
                    continue;
                QString mouth = cue.value("mouth").toString();
                QRectF r(pos(a), 29, qMax(2.0, pos(b) - pos(a) - 2), 24);
                p.setPen(QPen(QColor("#8990ad"), 1));
                p.setBrush(colors.value(mouth, QColor("#777a88")));
                p.drawRoundedRect(r, 4, 4);
                p.setPen(Qt::white);
                if (r.width() > 16)
                    p.drawText(r, Qt::AlignCenter, mouth);
            }
        const int local = m_frame - m_clip.value("start_frame").toInt();
        if (local >= 0 && local <= length)
        {
            const auto x = 6 + local * scale;
            p.setPen(QPen(QColor("#c4a9fa"), 2));
            p.drawLine(QPointF(x, 20), QPointF(x, height()));
        }
    }
    void mousePressEvent(QMouseEvent *event) override
    {
        int length = m_clip.value("duration_frames").toInt();
        if (length > 0 && seek)
            seek(m_clip.value("start_frame").toInt() +
                 qBound(0, qRound((event->position().x() - 6) * length / qMax(1, width() - 12)), length - 1));
    }

  private:
    QJsonObject m_clip;
    int m_fps = 24, m_frame = 0;
};
} // namespace Studio
