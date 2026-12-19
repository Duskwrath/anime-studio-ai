#include "compositor.h"
#include "domain/project.h"
#include "services/tools.h"
#include <QPainter>
#include <QImageReader>
#include <QProcess>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QStorageInfo>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <cstdio>
namespace Studio
{
static bool active(const QJsonObject &clip, int frame)
{
    return frame >= clip.value("start_frame").toInt() &&
           frame < clip.value("start_frame").toInt() + clip.value("duration_frames").toInt();
}
static bool enabled(const QJsonObject &track, const QJsonArray &tracks, const QString &scene)
{
    if (track.value("muted").toBool() || !track.value("visible").toBool(true))
        return false;
    for (const auto &v : tracks)
    {
        const auto t = v.toObject();
        if (t.value("scene_id").toString() == scene && t.value("solo").toBool() &&
            t.value("kind") == track.value("kind"))
            return track.value("solo").toBool();
    }
    return true;
}
static double valueAt(const QJsonObject &clip, const QString &key, int frame, double fallback)
{
    auto previous = QJsonObject{};
    auto next = QJsonObject{};
    for (const auto &v : clip.value("keyframes").toArray())
    {
        const auto k = v.toObject();
        if (!k.contains(key))
            continue;
        const int f = k.value("frame").toInt();
        if (f <= frame && (previous.isEmpty() || f > previous.value("frame").toInt()))
            previous = k;
        if (f > frame && (next.isEmpty() || f < next.value("frame").toInt()))
            next = k;
    }
    if (previous.isEmpty())
        return clip.value(key).toDouble(fallback);
    if (next.isEmpty() || previous.value("hold").toBool())
        return previous.value(key).toDouble(fallback);
    const double ratio = double(frame - previous.value("frame").toInt()) /
                         (next.value("frame").toInt() - previous.value("frame").toInt());
    return previous.value(key).toDouble() +
           ratio * (next.value(key).toDouble() - previous.value(key).toDouble());
}
QString Compositor::mouthAt(const QJsonObject &project, const QString &scene, const QString &rig, int frame)
{
    const auto tracks = project.value("tracks").toArray();
    for (const auto &v : project.value("clips").toArray())
    {
        const auto c = v.toObject();
        const auto t = findItem(tracks, c.value("track_id").toString());
        if (c.value("scene_id").toString() != scene || t.value("kind") != "dialogue" ||
            t.value("speaker_id").toString() != rig || !active(c, frame) || !enabled(t, tracks, scene))
            continue;
        const int source = frame - c.value("start_frame").toInt() + c.value("source_in_frame").toInt();
        for (const auto &key : {"overrides", "cues"})
            for (const auto &cue : c.value(key).toArray())
            {
                const auto o = cue.toObject();
                if (source >= o.value("start").toInt() && source < o.value("end").toInt())
                    return o.value("mouth").toString("X");
            }
    }
    return "X";
}
QImage Compositor::load(const QString &path, QSize size, double seconds)
{
    if (path.isEmpty())
        return {};
    const auto key = path + QString("|%1x%2|%3").arg(size.width()).arg(size.height()).arg(seconds, 0, 'f', 4);
    if (auto result = m_cache.object(key))
        return *result;
    QImage image;
    if (seconds < 0)
    {
        QImageReader reader(path);
        reader.setAutoTransform(true);
        const auto native = reader.size();
        if (native.isValid())
            reader.setScaledSize(native.scaled(size, Qt::KeepAspectRatio));
        image = reader.read();
    }
    else
    {
        const auto r = runProcess(
            executable("ffmpeg"),
            {"-v", "error", "-ss", QString::number(seconds, 'f', 5), "-i", path, "-frames:v", "1", "-vf",
             QString("scale=%1:%2:force_original_aspect_ratio=decrease").arg(size.width()).arg(size.height()),
             "-f", "image2pipe", "-vcodec", "png", "-"},
            10000);
        if (r.ok)
            image.loadFromData(r.output);
    }
    if (!image.isNull())
        m_cache.insert(key, new QImage(image), qMax(1, int(image.sizeInBytes() / 1024)));
    return image;
}
QImage Compositor::frame(const QJsonObject &project, const QString &directory, const QString &scene,
                         int frame, QSize output)
{
    QImage image(output, QImage::Format_RGB32);
    image.fill(QColor("#10141c"));
    QPainter painter(&image);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.setRenderHint(QPainter::Antialiasing);
    const auto canvas = project.value("canvas").toObject();
    const int fps = qMax(1, canvas.value("fps_num").toInt(24));
    const auto tracks = project.value("tracks").toArray();
    const auto assets = project.value("assets").toArray();
    const double sx = double(output.width()) / qMax(1, canvas.value("width").toInt(1280)),
                 sy = double(output.height()) / qMax(1, canvas.value("height").toInt(720));
    const auto camera = findItem(project.value("scenes").toArray(), scene).value("camera").toObject();
    painter.translate(output.width() / 2.0, output.height() / 2.0);
    painter.translate(valueAt(camera, "x", frame, 0) * sx, valueAt(camera, "y", frame, 0) * sy);
    painter.scale(valueAt(camera, "scale", frame, 1), valueAt(camera, "scale", frame, 1));
    painter.translate(-output.width() / 2.0, -output.height() / 2.0);
    for (const auto &tv : tracks)
    {
        const auto t = tv.toObject();
        const auto kind = t.value("kind").toString();
        if (t.value("scene_id").toString() != scene || !enabled(t, tracks, scene) || kind == "audio" ||
            kind == "dialogue")
            continue;
        for (const auto &cv : project.value("clips").toArray())
        {
            const auto c = cv.toObject();
            if (c.value("track_id") != t.value("id") || !active(c, frame))
                continue;
            painter.save();
            const int local = frame - c.value("start_frame").toInt();
            painter.setOpacity(qBound(0.0, valueAt(c, "opacity", local, 1), 1.0));
            painter.translate(output.width() / 2.0 + valueAt(c, "x", local, 0) * sx,
                              output.height() / 2.0 + valueAt(c, "y", local, 0) * sy);
            painter.rotate(valueAt(c, "rotation", local, 0));
            const double scale = valueAt(c, "scale", local, 1);
            painter.scale(scale, scale);
            auto draw = [&](const QImage &source, QPointF offset, double factor = 1.0)
            {
                if (source.isNull())
                    return;
                const QSizeF fitted = source.size().scaled(output, Qt::KeepAspectRatio);
                const QSizeF finalSize = fitted * factor;
                painter.drawImage(
                    QRectF(offset - QPointF(finalSize.width() / 2, finalSize.height() / 2), finalSize),
                    source);
            };
            const auto rig = findItem(project.value("characters").toArray(), c.value("rig_id").toString());
            if (!rig.isEmpty())
            {
                const auto drawAsset = [&](const QString &asset, QPointF offset, double factor = 1.0)
                { draw(load(Project::resolve(directory, findItem(assets, asset)), output), offset, factor); };
                double breathPeriod = rig.value("breath_period").toDouble(3.0);
                double breathAmplitude = rig.value("breath_amplitude").toDouble();
                if (breathPeriod > 0 && breathAmplitude != 0)
                    painter.translate(0,
                                      std::sin((double(local) / fps) / breathPeriod * 2 * 3.141592653589793) *
                                          breathAmplitude * sy);
                const auto visibility = rig.value("layer_visibility").toObject();
                if (visibility.value("body").toBool(true))
                    drawAsset(rig.value("body").toString(), {});
                painter.save();
                painter.translate(rig.value("head_x").toDouble() * sx, rig.value("head_y").toDouble() * sy);
                painter.rotate(rig.value("head_rotation").toDouble());
                const auto headScale = rig.value("head_scale").toDouble(1);
                painter.scale(headScale, headScale);
                if (visibility.value("head").toBool(true))
                    drawAsset(rig.value("head").toString(), {});
                const double blinkSeconds = rig.value("blink_period").toDouble(4);
                const int blinkPeriod = qMax(1, qRound(blinkSeconds * fps));
                const bool blink =
                    blinkSeconds > 0 &&
                    (local + rig.value("blink_phase").toInt()) % blinkPeriod < qMax(1, fps / 8);
                if (visibility.value("eyes").toBool(true))
                    drawAsset(rig.value(blink ? "eyes_closed" : "eyes_open").toString(), {});
                const auto map = rig.value("mouths").toObject();
                const auto mouth = mouthAt(project, scene, rig.value("id").toString(), frame);
                auto mouthAsset = map.value(mouth).toString();
                if (mouthAsset.isEmpty())
                    mouthAsset = map.value(rig.value("mouth_fallbacks").toObject().value(mouth).toString("X"))
                                     .toString();
                if (mouthAsset.isEmpty())
                    mouthAsset = map.value("X").toString();
                if (visibility.value("mouth").toBool(true))
                    drawAsset(mouthAsset,
                              {rig.value("mouth_x").toDouble() * sx, rig.value("mouth_y").toDouble() * sy},
                              rig.value("mouth_scale").toDouble(0.15));
                painter.restore();
            }
            else if (kind == "subtitle")
            {
                painter.setPen(Qt::white);
                QFont font;
                font.setPixelSize(qMax(14, output.height() / 22));
                painter.setFont(font);
                painter.drawText(QRectF(-output.width() / 2.0, output.height() * 0.25, output.width(),
                                        output.height() * 0.2),
                                 Qt::AlignCenter | Qt::TextWordWrap, c.value("text").toString());
            }
            else
            {
                const auto a = findItem(assets, c.value("asset_id").toString());
                const double time = a.value("kind") == "video"
                                        ? double(local + c.value("source_in_frame").toInt()) / fps
                                        : -1;
                draw(load(Project::resolve(directory, a), output, time), {});
            }
            painter.restore();
        }
    }
    painter.end();
    return image;
}
QString exportMovie(const ExportRequest &r, std::atomic_bool &cancel,
                    const std::function<void(int)> &progress)
{
    const auto ffmpeg = executable("ffmpeg");
    if (ffmpeg.isEmpty())
        return QObject::tr("FFmpeg is missing.");
    if (!r.size.isValid() || r.size.width() % 2 || r.size.height() % 2 || r.count <= 0)
        return QObject::tr("Select valid even output dimensions and range.");
    const auto fps = qMax(1, r.project.value("canvas").toObject().value("fps_num").toInt(24));
    const auto suffix = QFileInfo(r.output).suffix().toLower();
    const bool webm = suffix == "webm";
    const auto temp = QFileInfo(r.output).absolutePath() + "/." + uid() + "." + suffix;
    QStringList arguments{"-y",
                          "-v",
                          "error",
                          "-f",
                          "rawvideo",
                          "-pix_fmt",
                          "rgba",
                          "-s",
                          QString("%1x%2").arg(r.size.width()).arg(r.size.height()),
                          "-r",
                          QString::number(fps),
                          "-i",
                          "pipe:0"};
    QStringList mix;
    int input = 1;
    const auto tracks = r.project.value("tracks").toArray(), assets = r.project.value("assets").toArray();
    arguments << "-f" << "lavfi" << "-i" << "anullsrc=r=48000:cl=stereo";
    mix << "[1:a]";
    input++;
    QHash<QString, int> sceneOffsets;
    QList<QPair<QString, int>> orderedScenes;
    int total = 0;
    for (const auto &v : r.project.value("scenes").toArray())
    {
        const auto scene = v.toObject();
        const auto id = scene.value("id").toString();
        if (!r.scene.isEmpty() && id != r.scene)
            continue;
        int length = scene.value("duration_frames").toInt();
        for (const auto &cv : r.project.value("clips").toArray())
        {
            const auto c = cv.toObject();
            if (c.value("scene_id").toString() == id)
                length = qMax(length, c.value("start_frame").toInt() + c.value("duration_frames").toInt());
        }
        sceneOffsets.insert(id, total);
        orderedScenes.append({id, total});
        total += length;
    }
    if (orderedScenes.isEmpty() || r.first < 0 || r.first + r.count > total)
        return QObject::tr("Export range is outside the selected scenes.");
    QStringList filters;
    for (const auto &cv : r.project.value("clips").toArray())
    {
        auto c = cv.toObject();
        auto t = findItem(tracks, c.value("track_id").toString());
        const auto kind = t.value("kind").toString();
        const auto sceneId = c.value("scene_id").toString();
        if (!sceneOffsets.contains(sceneId) || (kind != "audio" && kind != "dialogue") ||
            !enabled(t, tracks, sceneId))
            continue;
        const int start = sceneOffsets.value(sceneId) + c.value("start_frame").toInt(),
                  end = start + c.value("duration_frames").toInt(), begin = qMax(start, r.first),
                  finish = qMin(end, r.first + r.count);
        if (finish <= begin)
            continue;
        auto path = Project::resolve(r.directory, findItem(assets, c.value("asset_id").toString()));
        if (!QFileInfo::exists(path))
            return QObject::tr("Missing audio: %1").arg(path);
        const auto offset = double(c.value("source_in_frame").toInt() + begin - start) / fps;
        const auto length = double(finish - begin) / fps;
        arguments << "-ss" << QString::number(offset, 'f', 6) << "-t" << QString::number(length, 'f', 6)
                  << "-i" << path;
        const auto label = QString("[a%1]").arg(input);
        const double elapsed = double(begin - start) / fps, clipLength = double(end - start) / fps;
        const auto fadeIn = c.value("fade_in").toDouble(), fadeOut = c.value("fade_out").toDouble();
        QString volume = QString::number(c.value("gain").toDouble(1), 'f', 6);
        if (fadeIn > 0)
            volume += QString("*min(1,max(0,(t+%1)/%2))").arg(elapsed, 0, 'f', 6).arg(fadeIn, 0, 'f', 6);
        if (fadeOut > 0)
            volume += QString("*min(1,max(0,(%1-t-%2)/%3))")
                          .arg(clipLength, 0, 'f', 6)
                          .arg(elapsed, 0, 'f', 6)
                          .arg(fadeOut, 0, 'f', 6);
        filters << QString("[%1:a]aresample=48000,aformat=channel_layouts=stereo,volume='%2':eval=frame,"
                           "adelay=%3S:all=1%4")
                       .arg(input)
                       .arg(volume)
                       .arg(qRound64(double(begin - r.first) * 48000 / fps))
                       .arg(label);
        mix << label;
        input++;
    }
    filters << mix.join("") + QString("amix=inputs=%1:duration=first:normalize=0,alimiter=limit=0.95[aout]")
                                  .arg(mix.size());
    arguments << "-filter_complex" << filters.join(';') << "-map" << "0:v" << "-map" << "[aout]" << "-t"
              << QString::number(double(r.count) / fps, 'f', 8) << "-c:v" << (webm ? "libvpx-vp9" : "libx264")
              << "-crf" << QString::number(r.quality) << "-pix_fmt" << "yuv420p" << "-c:a"
              << (webm ? "libopus" : "aac") << temp;
    QProcess encoder;
    encoder.start(ffmpeg, arguments);
    if (!encoder.waitForStarted(5000))
        return encoder.errorString();
    Compositor compositor;
    for (int i = 0; i < r.count; i++)
    {
        if (cancel.load() || encoder.state() == QProcess::NotRunning)
        {
            encoder.kill();
            encoder.waitForFinished(3000);
            QFile::remove(temp);
            return cancel ? QObject::tr("Export cancelled.")
                          : QString::fromUtf8(encoder.readAllStandardError());
        }
        const int absoluteFrame = r.first + i;
        auto shot = orderedScenes.first();
        for (const auto &entry : orderedScenes)
        {
            if (entry.second > absoluteFrame)
                break;
            shot = entry;
        }
        auto image = compositor.frame(r.project, r.directory, shot.first, absoluteFrame - shot.second, r.size)
                         .convertToFormat(QImage::Format_RGBA8888);
        if (encoder.write(reinterpret_cast<const char *>(image.constBits()), image.sizeInBytes()) < 0)
        {
            encoder.kill();
            encoder.waitForFinished();
            QFile::remove(temp);
            return QObject::tr("Cannot send frames to encoder.");
        }
        while (encoder.bytesToWrite() > 0 && encoder.state() != QProcess::NotRunning)
        {
            if (cancel.load())
                break;
            encoder.waitForBytesWritten(200);
        }
        progress((i + 1) * 95 / r.count);
    }
    encoder.closeWriteChannel();
    while (encoder.state() != QProcess::NotRunning && !encoder.waitForFinished(200))
    {
        if (cancel.load())
        {
            encoder.kill();
            encoder.waitForFinished();
            QFile::remove(temp);
            return QObject::tr("Export cancelled.");
        }
    }
    if (encoder.exitCode() != 0 || encoder.exitStatus() != QProcess::NormalExit)
    {
        const auto error = QString::fromUtf8(encoder.readAllStandardError());
        QFile::remove(temp);
        return error.isEmpty() ? QObject::tr("Encoding failed.") : error;
    }
    QString error;
    const auto media = probeMedia(temp, &error);
    if (media.isEmpty() || !media.value("has_audio").toBool() ||
        qAbs(media.value("duration").toDouble() - double(r.count) / fps) > 1.0 / fps + 0.03)
    {
        QFile::remove(temp);
        return QObject::tr("Encoded output failed verification. %1").arg(error);
    }
    if (std::rename(QFile::encodeName(temp).constData(), QFile::encodeName(r.output).constData()) != 0)
    {
        QFile::remove(temp);
        return QObject::tr("Cannot publish output file.");
    }
    progress(100);
    return {};
}
} // namespace Studio
