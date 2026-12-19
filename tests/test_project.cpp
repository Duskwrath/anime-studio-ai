#include <QtTest>
#include <QTemporaryDir>
#include <QDir>
#include "domain/project.h"
#include "rendering/compositor.h"
#include "services/tools.h"
#include "services/jobs.h"
using namespace Studio;
class ProjectTest : public QObject
{
    Q_OBJECT
  private slots:
    void portableProject()
    {
        QTemporaryDir temp;
        Project project;
        QString error;
        QVERIFY2(project.create(temp.path(), "မြန်မာ anime", {640, 360}, 24, 15, &error), qPrintable(error));
        const auto track = project.items("tracks").first().toObject().value("id").toString();
        project.addClip(track, "example", 12, 48);
        const auto clip = project.items("clips").first().toObject().value("id").toString();
        project.splitClip(clip, 36);
        QCOMPARE(project.items("clips").size(), 2);
        QCOMPARE(project.items("clips").last().toObject().value("source_in_frame").toInt(), 24);
        project.undo()->undo();
        QCOMPARE(project.items("clips").size(), 1);
        project.undo()->redo();
        QCOMPARE(project.items("clips").size(), 2);
        QVERIFY(project.save(&error));
        Project reopened;
        QVERIFY(reopened.open(QDir(temp.path()).filePath("project.json"), &error));
        QCOMPARE(reopened.items("clips"), project.items("clips"));
        QCOMPARE(reopened.fps(), 24);
    }
    void exportWithAudio()
    {
        if (executable("ffmpeg").isEmpty() || executable("ffprobe").isEmpty())
            QSKIP("FFmpeg not available");
        QTemporaryDir temp;
        Project project;
        QString error;
        QVERIFY2(project.create(temp.path(), "Render", {320, 180}, 24, 8, &error), qPrintable(error));
        QImage image(320, 180, QImage::Format_RGB32);
        image.fill(Qt::red);
        const auto imagePath = QDir(temp.path()).filePath("picture.png");
        QVERIFY(image.save(imagePath));
        const auto media = importMedia(temp.path(), imagePath, false, {}, &error);
        QVERIFY2(!media.isEmpty(), qPrintable(error));
        const auto wave = QDir(temp.path()).filePath("sound.wav");
        const auto tone = runProcess(executable("ffmpeg"), {"-y", "-v", "error", "-f", "lavfi", "-i",
                                                            "sine=frequency=440:duration=1", wave});
        QVERIFY2(tone.ok, qPrintable(tone.error));
        const auto audio = importMedia(temp.path(), wave, false, {}, &error);
        QVERIFY2(!audio.isEmpty(), qPrintable(error));
        project.setItems("assets", QJsonArray{media, audio}, "Import test media");
        const auto tracks = project.items("tracks");
        project.addClip(tracks.first().toObject().value("id").toString(), media.value("id").toString(), 0,
                        192);
        project.addClip(tracks[4].toObject().value("id").toString(), audio.value("id").toString(), 24, 24);
        auto faded = project.items("clips").last().toObject();
        faded["fade_in"] = 0.2;
        faded["fade_out"] = 0.3;
        project.updateClip(faded, "Audio fades");
        project.addScene("Second shot", 7);
        for (const auto &v : project.items("tracks"))
        {
            const auto track = v.toObject();
            if (track.value("scene_id").toString() == project.sceneId() &&
                track.value("name") == "Background")
            {
                project.addClip(track.value("id").toString(), media.value("id").toString(), 0, 168);
                break;
            }
        }
        project.addTrack("Dialogue B", "dialogue", "b");
        project.addClip(project.items("tracks").last().toObject().value("id").toString(),
                        audio.value("id").toString(), 48, 24);
        QCOMPARE(project.projectDuration(), 360);
        const auto output = QDir(temp.path()).filePath("output.mp4");
        ExportRequest req{project.data(), temp.path(), QString{}, output, {320, 180}, 0, 360, 23};
        std::atomic_bool cancel{false};
        error = exportMovie(req, cancel, [](int) {});
        QVERIFY2(error.isEmpty(), qPrintable(error));
        auto rendered = probeMedia(output, &error);
        QVERIFY2(rendered.value("has_audio").toBool(), qPrintable(error));
        QCOMPARE(rendered.value("fps").toString(), QString("24/1"));
        QVERIFY(qAbs(rendered.value("duration").toDouble() - 15.0) < 0.05);
        Compositor compositor;
        QCOMPARE(compositor.frame(project.data(), temp.path(), project.sceneId(), 10, {320, 180})
                     .pixelColor(160, 90),
                 QColor(Qt::red));
    }
    void timelineBoundsAndSplit()
    {
        QTemporaryDir temp;
        Project project;
        QString error;
        QVERIFY(project.create(temp.path(), "Timeline", {320, 180}, 24, 10, &error));
        QJsonObject audio{{"id", "voice"}, {"kind", "audio"}, {"duration", 2.0}};
        project.setItems("assets", QJsonArray{audio}, "Asset");
        project.addTrack("Speaker A", "dialogue", "a");
        auto track = project.items("tracks").last().toObject().value("id").toString();
        project.addClip(track, "voice", 0, 100);
        QCOMPARE(project.items("clips").first().toObject().value("duration_frames").toInt(), 48);
        project.addClip(track, "voice", 24, 24);
        QCOMPARE(project.items("clips").size(), 1);
        auto c = project.items("clips").first().toObject();
        c["keyframes"] =
            QJsonArray{QJsonObject{{"frame", 0}, {"x", 0}}, QJsonObject{{"frame", 48}, {"x", 48}}};
        project.updateClip(c, "Keyframes");
        project.splitClip(c.value("id").toString(), 24);
        QCOMPARE(project.items("clips").size(), 2);
        auto right = project.items("clips").last().toObject();
        QCOMPARE(right.value("source_in_frame").toInt(), 24);
        QCOMPARE(right.value("keyframes").toArray().first().toObject().value("frame").toInt(), -24);
        project.undo()->undo();
        QCOMPARE(project.items("clips").size(), 1);
    }
    void diffusionValidation()
    {
        QTemporaryDir directory;
        const auto file = QDir(directory.path()).filePath("weights.gguf");
        QFile f(file);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("test");
        f.close();
        QJsonObject p{{"mode", "reference"}, {"model", file},      {"encoder", file}, {"vae", file},
                      {"reference", file},   {"prompt", "Sunset"}, {"width", 512},    {"height", 288},
                      {"frames", 17},        {"fps", 16},          {"steps", 20},     {"seed", 42}};
        QString error;
        QString help = "vid_gen --diffusion-model --t5xxl --vae --video-frames --fps --init-img --cfg-scale "
                       "--sampling-method --vae-tiling";
        auto args = diffusionArguments(p, "out.avi", help, &error);
        QVERIFY2(!args.isEmpty(), qPrintable(error));
        QVERIFY(args.contains("--t5xxl"));
        QVERIFY(args.contains("-i"));
        p["frames"] = 16;
        QVERIFY(diffusionArguments(p, "out.avi", help, &error).isEmpty());
        p["frames"] = 17;
        QVERIFY(diffusionArguments(p, "out.avi", "--model", &error).isEmpty());
    }
    void queueCancellationAndRetry()
    {
        QTemporaryDir temp;
        JobManager jobs;
        QSignalSpy spy(&jobs, &JobManager::updated);
        JobRequest slow;
        slow.id = "slow";
        slow.name = "Long job";
        slow.program = "/bin/sleep";
        slow.arguments = {"30"};
        jobs.enqueue(slow);
        jobs.cancel("slow");
        QTRY_VERIFY_WITH_TIMEOUT(!jobs.busy(), 5000);
        QCOMPARE(spy.last().at(0).toJsonObject().value("state").toString(), QString("Cancelled"));
        auto source = QDir(temp.path()).filePath("source");
        QFile f(source);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("data");
        f.close();
        JobRequest copy;
        copy.id = "copy";
        copy.name = "Copy";
        copy.program = "/bin/cp";
        copy.output = QDir(temp.path()).filePath("result");
        copy.arguments = {source, copy.output};
        jobs.enqueue(copy);
        QTRY_VERIFY_WITH_TIMEOUT(!jobs.busy(), 5000);
        QCOMPARE(spy.last().at(0).toJsonObject().value("state").toString(), QString("Succeeded"));
        jobs.retry("copy");
        QTRY_VERIFY_WITH_TIMEOUT(!jobs.busy(), 5000);
        auto latest = spy.last().at(0).toJsonObject();
        QCOMPARE(latest.value("state").toString(), QString("Succeeded"));
        QVERIFY(latest.value("output").toString() != copy.output);
        QVERIFY(QFileInfo::exists(copy.output));
    }
    void speakerIsolation()
    {
        QJsonObject cue{{"start", 0}, {"end", 12}, {"mouth", "D"}};
        QJsonObject track{{"id", "t"}, {"scene_id", "s"}, {"kind", "dialogue"}, {"speaker_id", "a"}};
        QJsonObject clip{{"scene_id", "s"},
                         {"track_id", "t"},
                         {"start_frame", 20},
                         {"duration_frames", 12},
                         {"cues", QJsonArray{cue}}};
        QJsonObject project{{"tracks", QJsonArray{track}}, {"clips", QJsonArray{clip}}};
        QCOMPARE(Compositor::mouthAt(project, "s", "a", 20), QString("D"));
        QCOMPARE(Compositor::mouthAt(project, "s", "b", 20), QString("X"));
        QCOMPARE(Compositor::mouthAt(project, "s", "a", 32), QString("X"));
        clip["overrides"] = QJsonArray{QJsonObject{{"start", 2}, {"end", 4}, {"mouth", "B"}}};
        project["clips"] = QJsonArray{clip};
        QCOMPARE(Compositor::mouthAt(project, "s", "a", 22), QString("B"));
        QCOMPARE(Compositor::mouthAt(project, "s", "a", 24), QString("D"));
    }
};
QTEST_MAIN(ProjectTest)
#include "test_project.moc"
