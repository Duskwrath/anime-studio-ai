#include "timeline.h"
#include "domain/project.h"
#include "widgets/studioicons.h"
#include "services/tools.h"
#include "rendering/compositor.h"
#include <algorithm>
#include <QGraphicsPixmapItem>
#include <QMenu>
#include <QContextMenuEvent>
#include <QFutureWatcher>
#include <QtConcurrent>
#include <QGraphicsScene>
#include <QGraphicsRectItem>
#include <QGraphicsSimpleTextItem>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QBrush>
#include <QPen>
namespace Studio
{
static constexpr int LabelWidth = 220, RowHeight = 32, Header = 32;
Timeline::Timeline(Project *project, QWidget *parent)
    : QGraphicsView(parent), m_project(project), m_scene(new QGraphicsScene(this))
{
    setScene(m_scene);
    setAlignment(Qt::AlignLeft | Qt::AlignTop);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setFocusPolicy(Qt::StrongFocus);
    setRenderHint(QPainter::Antialiasing);
    setBackgroundBrush(QColor("#17191f"));
    connect(project, &Project::changed, this, &Timeline::refresh);
    connect(project, &Project::sceneChanged, this, &Timeline::refresh);
}
void Timeline::setFrame(int frame)
{
    m_frame = qBound(0, frame, qMax(0, m_project->duration() - 1));
    if (m_playhead)
        m_playhead->setLine(LabelWidth + m_frame * m_zoom, 0, LabelWidth + m_frame * m_zoom,
                            m_scene->sceneRect().height());
}
void Timeline::setZoom(double zoom)
{
    m_zoom = zoom;
    refresh();
}
void Timeline::fitRange()
{
    m_zoom = qBound(0.08,
                    double(qMax(100, viewport()->width() - LabelWidth - 32)) / qMax(1, m_project->duration()),
                    15.0);
    refresh();
}
void Timeline::refresh()
{
    m_dragging = false;
    m_scene->clear();
    m_trackRows.clear();
    m_playhead = nullptr;
    m_dragItem = nullptr;
    const auto tracks = m_project->items("tracks"), clips = m_project->items("clips"),
               assets = m_project->items("assets");
    const int width = qMax(viewport()->width() - 3, int(m_project->duration() * m_zoom) + LabelWidth + 30);
    int row = 0;
    auto label = [this](QString text, double x, double y, QColor color)
    {
        auto *item = m_scene->addSimpleText(text);
        item->setBrush(color);
        item->setPos(x, y);
        return item;
    };
    m_scene->addRect(0, 0, width, Header, Qt::NoPen, QColor("#2a2d35"));
    const int tick = qMax(1, qRound(m_project->fps() / 4.0));
    for (int frame = 0; frame <= m_project->duration(); frame += tick)
    {
        const qreal x = LabelWidth + frame * m_zoom;
        const bool major = frame % qMax(1, m_project->fps()) < tick;
        m_scene->addLine(x, major ? 19 : 25, x, Header, QPen(QColor("#626673")));
        if (major)
            label(QString::number(double(frame) / m_project->fps(), 'f', 0) + "s", x + 3, 1,
                  QColor("#e4e4eb"));
    }
    for (const auto &v : tracks)
    {
        auto t = v.toObject();
        if (t.value("scene_id").toString() != m_project->sceneId())
            continue;
        const int y = Header + row * RowHeight;
        m_trackRows << t.value("id").toString();
        m_scene->addRect(0, y, width, RowHeight, QPen(QColor("#343640")),
                         QColor(row % 2 ? "#202229" : "#1d1f26"));
        m_scene->addRect(0, y, LabelWidth, RowHeight, QPen(QColor("#393b44")), QColor("#272a33"));
        const auto kind = t.value("kind").toString();
        auto addIcon = [&](QString icon, int x, QString action, QColor color)
        {
            auto *g = m_scene->addPixmap(studioIcon(icon, color).pixmap(17, 17));
            g->setPos(x, y + 9);
            g->setData(1, action);
            g->setData(2, t.value("id").toString());
        };
        addIcon("eye", 12, "visible",
                t.value("visible").toBool(true) ? QColor("#e9e9f0") : QColor("#777986"));
        addIcon("lock", 42, "locked", t.value("locked").toBool() ? QColor("#b39af8") : QColor("#848793"));
        addIcon(kind == "audio" || kind == "dialogue" ? "audio"
                : kind == "character"                 ? "user"
                : kind == "subtitle"                  ? "script"
                                                      : "image",
                72, "", QColor("#e9e9f0"));
        label(t.value("name").toString() + (t.value("muted").toBool() ? " [M]" : "") +
                  (t.value("solo").toBool() ? " [S]" : ""),
              98, y + 8, QColor("#e9e9f0"));
        for (int f = 0; f <= m_project->duration(); f += m_project->fps())
            m_scene->addLine(LabelWidth + f * m_zoom, y, LabelWidth + f * m_zoom, y + RowHeight,
                             QPen(QColor("#33353d")));
        for (const auto &cv : clips)
        {
            auto c = cv.toObject();
            if (c.value("track_id") != t.value("id"))
                continue;
            const auto id = c.value("id").toString();
            const auto a = findItem(assets, c.value("asset_id").toString());
            const auto rig = findItem(m_project->items("characters"), c.value("rig_id").toString());
            const auto kind = t.value("kind").toString();
            const QColor color = kind == "audio" || kind == "dialogue" ? QColor("#175e61")
                                 : kind == "character"                 ? QColor("#68518f")
                                                                       : QColor("#7056a0");
            const auto x = LabelWidth + c.value("start_frame").toInt() * m_zoom;
            const auto w = qMax(3.0, c.value("duration_frames").toInt() * m_zoom);
            auto *item = m_scene->addRect(
                0, 0, w, RowHeight - 7,
                QPen(id == m_selected ? QColor("#d2bdff") : QColor("#8493aa"), id == m_selected ? 2 : 1),
                color);
            item->setPos(x, y + 3);
            item->setData(0, id);
            item->setToolTip(a.value("name").toString(rig.value("name").toString("Subtitle")));
            if ((kind == "audio" || kind == "dialogue") && w > 35)
            {
                auto path = m_project->assetPath(c.value("asset_id").toString());
                if (m_waves.contains(path) && !m_waves.value(path).isNull())
                {
                    const auto image = m_waves.value(path);
                    double total = qMax(0.001, a.value("duration").toDouble());
                    int sx = qBound(0,
                                    int(c.value("source_in_frame").toInt() / double(m_project->fps()) /
                                        total * image.width()),
                                    qMax(0, image.width() - 1));
                    int sw = qMax(
                        1, qMin(image.width() - sx, int(c.value("duration_frames").toInt() /
                                                        double(m_project->fps()) / total * image.width())));
                    auto cropped = image.copy(sx, 0, sw, image.height());
                    auto *wave = new QGraphicsPixmapItem(
                        QPixmap::fromImage(cropped.scaled(qMax(1, int(w) - 5), 12, Qt::IgnoreAspectRatio,
                                                          Qt::SmoothTransformation)),
                        item);
                    wave->setPos(3, 16);
                    wave->setOpacity(0.85);
                }
                else
                    requestWave(path);
            }
            auto *text = new QGraphicsSimpleTextItem(item->toolTip().left(qMax(0, int(w / 8))), item);
            text->setBrush(Qt::white);
            text->setPos(7, 5);
        }
        row++;
        if (kind == "dialogue")
        {
            QList<QJsonObject> baked;
            for (const auto &v : clips)
            {
                auto c = v.toObject();
                if (c.value("track_id") == t.value("id") && c.value("show_mouth_cues").toBool())
                    baked.append(c);
            }
            if (!baked.isEmpty())
            {
                const int laneY = Header + row * RowHeight;
                m_trackRows << QString{};
                m_scene->addRect(0, laneY, width, RowHeight, QPen(QColor("#343640")), QColor("#1d1f26"));
                m_scene->addRect(0, laneY, LabelWidth, RowHeight, QPen(QColor("#393b44")), QColor("#272a33"));
                auto *symbol = m_scene->addPixmap(studioIcon("mouth").pixmap(18, 18));
                symbol->setPos(72, laneY + 7);
                const auto speaker =
                    findItem(m_project->items("characters"), t.value("speaker_id").toString())
                        .value("name")
                        .toString();
                label(tr("Mouth %1").arg(speaker), 98, laneY + 7, QColor("#e9e9f0"));
                for (const auto &c : baked)
                {
                    const int start = c.value("start_frame").toInt(),
                              source = c.value("source_in_frame").toInt(),
                              length = c.value("duration_frames").toInt();
                    QList<int> boundaries{0, length};
                    for (const auto &key : {"cues", "overrides"})
                        for (const auto &v : c.value(key).toArray())
                        {
                            auto cue = v.toObject();
                            boundaries << qBound(0, cue.value("start").toInt() - source, length)
                                       << qBound(0, cue.value("end").toInt() - source, length);
                        }
                    std::sort(boundaries.begin(), boundaries.end());
                    boundaries.erase(std::unique(boundaries.begin(), boundaries.end()), boundaries.end());
                    for (int i = 0; i + 1 < boundaries.size(); ++i)
                    {
                        const int a = boundaries[i], b = boundaries[i + 1];
                        const auto mouth = Compositor::mouthAt(m_project->data(), m_project->sceneId(),
                                                               t.value("speaker_id").toString(), start + a);
                        double x = LabelWidth + (start + a) * m_zoom, w = qMax(1., (b - a) * m_zoom - 1);
                        auto *segment =
                            m_scene->addRect(x, laneY + 3, w, RowHeight - 7, QPen(QColor("#9284bb")),
                                             QColor(mouth == "X" ? "#5d526e" : "#74599e"));
                        segment->setData(0, c.value("id").toString());
                        segment->setData(1, "cue");
                        segment->setData(2, c.value("id").toString());
                        if (w > 14)
                        {
                            auto *text = new QGraphicsSimpleTextItem(mouth, segment);
                            text->setBrush(Qt::white);
                            text->setPos(x + 5, laneY + 5);
                        }
                    }
                }
                row++;
            }
        }
    }
    m_scene->setSceneRect(0, 0, width, qMax(120, Header + row * RowHeight));
    m_playhead = m_scene->addLine(0, 0, 0, 0, QPen(QColor("#bb95f4"), 2));
    m_playhead->setZValue(10);
    setFrame(m_frame);
}
void Timeline::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
    {
        QGraphicsView::mousePressEvent(event);
        return;
    }
    const auto point = mapToScene(event->pos());
    auto *item = itemAt(event->pos());
    if (item && (item->data(1).toString() == "visible" || item->data(1).toString() == "locked"))
    {
        auto t = findItem(m_project->items("tracks"), item->data(2).toString());
        auto key = item->data(1).toString();
        t[key] = !t.value(key).toBool(key == "visible");
        m_project->setItems("tracks", replace(m_project->items("tracks"), t), tr("Track visibility or lock"));
        event->accept();
        return;
    }
    while (item && !item->data(0).isValid())
        item = item->parentItem();
    if (item && item->data(1).toString() == "cue")
    {
        m_selected = item->data(0).toString();
        setFrame(qRound((point.x() - LabelWidth) / m_zoom));
        emit frameChanged(m_frame);
        emit clipSelected(m_selected);
        event->accept();
        return;
    }
    if (item)
    {
        m_selected = item->data(0).toString();
        auto c = findItem(m_project->items("clips"), m_selected);
        auto t = findItem(m_project->items("tracks"), c.value("track_id").toString());
        m_dragging = !t.value("locked").toBool();
        m_dragItem = item;
        m_dragStart = qRound((point.x() - LabelWidth) / m_zoom);
        m_originalStart = c.value("start_frame").toInt();
        m_originalDuration = c.value("duration_frames").toInt();
        const auto localX = item->mapFromScene(point).x();
        m_trim = localX < 7 ? -1 : (localX > item->boundingRect().width() - 7 ? 1 : 0);
        emit clipSelected(m_selected);
        if (!m_dragging)
            refresh();
    }
    else
    {
        setFrame(qRound((point.x() - LabelWidth) / m_zoom));
        emit frameChanged(m_frame);
        m_selected.clear();
        emit clipSelected({});
        refresh();
    }
    event->accept();
}
void Timeline::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_dragging || !m_dragItem)
        return;
    const int delta = qRound((mapToScene(event->pos()).x() - LabelWidth) / m_zoom) - m_dragStart;
    if (m_trim == 0)
        m_dragItem->setX(LabelWidth + qMax(0, m_originalStart + delta) * m_zoom);
}
void Timeline::mouseReleaseEvent(QMouseEvent *event)
{
    if (!m_dragging)
        return;
    m_dragging = false;
    const int delta = qRound((mapToScene(event->pos()).x() - LabelWidth) / m_zoom) - m_dragStart;
    auto c = findItem(m_project->items("clips"), m_selected);
    if (c.isEmpty())
        return;
    if (m_trim == 0)
    {
        int start = qMax(0, m_originalStart + delta);
        if (m_snap)
        {
            int target = m_frame;
            int distance = qAbs(start - target);
            for (const auto &v : m_project->items("clips"))
            {
                const auto other = v.toObject();
                if (other.value("id") == c.value("id") || other.value("scene_id") != c.value("scene_id"))
                    continue;
                for (const int edge :
                     {other.value("start_frame").toInt(),
                      other.value("start_frame").toInt() + other.value("duration_frames").toInt()})
                {
                    if (qAbs(start - edge) < distance)
                    {
                        target = edge;
                        distance = qAbs(start - edge);
                    }
                }
            }
            if (distance * m_zoom < 10)
                start = target;
        }
        c["start_frame"] = start;
        int targetRow = int((mapToScene(event->pos()).y() - Header) / RowHeight);
        if (targetRow >= 0 && targetRow < m_trackRows.size())
        {
            auto current = findItem(m_project->items("tracks"), c.value("track_id").toString());
            auto target = findItem(m_project->items("tracks"), m_trackRows[targetRow]);
            if (!target.value("locked").toBool() && target.value("kind") == current.value("kind") &&
                (current.value("kind") != "dialogue" ||
                 target.value("speaker_id") == current.value("speaker_id")))
                c["track_id"] = target.value("id");
        }
    }
    else if (m_trim < 0)
    {
        const int change =
            qBound(-qMin(m_originalStart, c.value("source_in_frame").toInt()), delta, m_originalDuration - 1);
        c["start_frame"] = m_originalStart + change;
        c["duration_frames"] = m_originalDuration - change;
        c["source_in_frame"] = c.value("source_in_frame").toInt() + change;
    }
    else
        c["duration_frames"] = qMax(1, m_originalDuration + delta);
    m_project->updateClip(c, tr("Move or trim clip"));
    refresh();
}
void Timeline::requestWave(const QString &path)
{
    if (path.isEmpty() || m_pendingWaves.contains(path) || m_waves.contains(path))
        return;
    m_pendingWaves.insert(path);
    auto *watcher = new QFutureWatcher<QImage>(this);
    connect(watcher, &QFutureWatcher<QImage>::finished, this,
            [this, watcher, path]
            {
                auto image = watcher->result();
                watcher->deleteLater();
                m_pendingWaves.remove(path);
                if (m_waves.size() >= 32)
                    m_waves.erase(m_waves.begin());
                m_waves.insert(path, image);
                if (!m_dragging)
                    refresh();
            });
    watcher->setFuture(QtConcurrent::run(
        [path]
        {
            QImage image;
            auto result = runProcess(executable("ffmpeg"),
                                     {"-v", "error", "-i", path, "-filter_complex",
                                      "showwavespic=s=900x48:colors=0x6ce6df", "-frames:v", "1", "-f",
                                      "image2pipe", "-vcodec", "png", "-"},
                                     20000);
            if (result.ok)
                image.loadFromData(result.output);
            return image;
        }));
}
void Timeline::contextMenuEvent(QContextMenuEvent *event)
{
    auto position = mapToScene(event->pos());
    int row = int((position.y() - Header) / RowHeight);
    if (position.x() > LabelWidth || row < 0 || row >= m_trackRows.size() || m_trackRows[row].isEmpty())
        return;
    auto track = findItem(m_project->items("tracks"), m_trackRows[row]);
    QMenu menu;
    auto *mute = menu.addAction(tr("Mute"));
    mute->setCheckable(true);
    mute->setChecked(track.value("muted").toBool());
    auto *solo = menu.addAction(tr("Solo"));
    solo->setCheckable(true);
    solo->setChecked(track.value("solo").toBool());
    auto *up = menu.addAction(tr("Move track up"));
    auto *down = menu.addAction(tr("Move track down"));
    auto *selected = menu.exec(event->globalPos());
    if (selected == mute || selected == solo)
    {
        auto key = selected == mute ? "muted" : "solo";
        track[key] = selected->isChecked();
        m_project->setItems("tracks", replace(m_project->items("tracks"), track), tr("Track options"));
    }
    else if (selected == up || selected == down)
    {
        auto tracks = m_project->items("tracks");
        int other = row + (selected == up ? -1 : 1);
        if (other >= 0 && other < m_trackRows.size())
        {
            int a = -1, b = -1;
            for (int i = 0; i < tracks.size(); i++)
            {
                auto id = tracks[i].toObject().value("id").toString();
                if (id == m_trackRows[row])
                    a = i;
                if (id == m_trackRows[other])
                    b = i;
            }
            if (a >= 0 && b >= 0)
            {
                auto v = tracks[a];
                QJsonValue swap = v;
                tracks[a] = tracks[b];
                tracks[b] = swap;
                m_project->setItems("tracks", tracks, tr("Reorder tracks"));
            }
        }
    }
}
void Timeline::keyPressEvent(QKeyEvent *e)
{
    switch (e->key())
    {
    case Qt::Key_Left:
        setFrame(m_frame - 1);
        emit frameChanged(m_frame);
        break;
    case Qt::Key_Right:
        setFrame(m_frame + 1);
        emit frameChanged(m_frame);
        break;
    case Qt::Key_S:
        m_project->splitClip(m_selected, m_frame);
        break;
    case Qt::Key_Delete:
        m_project->removeClip(m_selected);
        break;
    default:
        QGraphicsView::keyPressEvent(e);
    }
}
} // namespace Studio
