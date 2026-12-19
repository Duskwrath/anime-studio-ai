#include <QString>
#include "screen_smoke.h"
#include "ui/mainwindow.h"
#include "services/tools.h"
#include <QApplication>
#include <QTemporaryDir>
#include <QSettings>
#include <QListWidget>
#include <QStackedWidget>
#include <QPainter>
#include <QDir>
#include <QTimer>
#include <QLabel>
#include <QImage>
#include <QLinearGradient>
#include <QDebug>
int runUiSmoke(QApplication &app, const QString &screenshots)
{
    QTemporaryDir directory;
    if (!directory.isValid())
        return 1;
    qputenv("XDG_CACHE_HOME", QDir(directory.path()).filePath("cache").toUtf8());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, directory.path());
    Studio::MainWindow window;
    window.resize(1440, 900);
    window.show();
    auto *project = window.findChild<Studio::Project *>();
    auto *navigation = window.findChild<QListWidget *>("navigation");
    if (!project || !navigation)
        return 2;
    QString error;
    if (!project->create(QDir(directory.path()).filePath("studio"), QStringLiteral("UI test project"),
                         {1280, 720}, 24, 15, &error))
    {
        qWarning() << error;
        return 3;
    }
    QImage background(1280, 720, QImage::Format_RGB32);
    QPainter painter(&background);
    QLinearGradient gradient(0, 0, 0, 720);
    gradient.setColorAt(0, QColor("#35315d"));
    gradient.setColorAt(0.65, QColor("#d99077"));
    gradient.setColorAt(1, QColor("#30364b"));
    painter.fillRect(background.rect(), gradient);
    painter.setBrush(QColor("#f9c28b"));
    painter.setPen(Qt::NoPen);
    painter.drawEllipse(QRect(790, 210, 125, 125));
    for (int i = 0; i < 18; i++)
    {
        painter.setBrush(QColor(35 + i % 3 * 9, 43 + i % 3 * 7, 66 + i % 3 * 5));
        painter.drawRect(i * 75, 490 + (i * 47) % 110, 64, 230);
    }
    painter.end();
    auto assetPath = QDir(directory.path()).filePath("Test sunset.png");
    background.save(assetPath);
    auto a = Studio::importMedia(project->directory(), assetPath, false, {}, &error);
    if (a.isEmpty())
        return 4;
    project->setItems("assets", QJsonArray{a}, "Test asset");
    project->addClip(project->items("tracks").first().toObject().value("id").toString(),
                     a.value("id").toString(), 0, 360);
    QJsonObject rig{{"id", Studio::uid()}, {"name", "Character A"},      {"full_name", "A"},
                    {"role", "Main"},      {"reference", a.value("id")}, {"mouths", QJsonObject{}}};
    QJsonObject mouths;
    QJsonArray assets = project->items("assets");
    for (const auto &shape : {"A", "B", "C", "D", "E", "F", "G", "H", "X"})
    {
        QImage mouth(200, 90, QImage::Format_RGB32);
        mouth.fill(QColor("#cc9a8c"));
        QPainter draw(&mouth);
        draw.setPen(QPen(QColor("#53303d"), 4));
        draw.setBrush(QColor("#8d444e"));
        int height = shape[0] == 'X' ? 2 : 12 + (shape[0] - 'A') * 4;
        draw.drawEllipse(QRect(65, 45 - height / 2, 70, height));
        draw.end();
        const auto p = QDir(directory.path()).filePath(QString("mouth_%1.png").arg(shape));
        mouth.save(p);
        auto asset = Studio::importMedia(project->directory(), p, false, {}, &error);
        if (!asset.isEmpty())
        {
            mouths[shape] = asset.value("id");
            assets.append(asset);
        }
    }
    rig["mouths"] = mouths;
    auto second = rig;
    second["id"] = Studio::uid();
    second["name"] = "Character B";
    second["role"] = "Supporting";
    project->setItems("characters", QJsonArray{rig, second}, "Test rigs");
    auto voice = QDir(directory.path()).filePath("voice.wav");
    if (Studio::runProcess(Studio::executable("ffmpeg"),
                           {"-y", "-v", "error", "-f", "lavfi", "-i", "sine=frequency=340:duration=3", voice})
            .ok)
    {
        auto audio = Studio::importMedia(project->directory(), voice, false, {}, &error);
        if (!audio.isEmpty())
        {
            assets.append(audio);
            project->setItems("assets", assets, "Test assets");
            project->addTrack("Voice A", "dialogue", rig.value("id").toString());
            auto track = project->items("tracks").last().toObject().value("id").toString();
            project->addClip(track, audio.value("id").toString(), 72, 72);
            auto clip = project->items("clips").last().toObject();
            clip["cues"] = QJsonArray{QJsonObject{{"start", 0}, {"end", 24}, {"mouth", "A"}},
                                      QJsonObject{{"start", 24}, {"end", 48}, {"mouth", "D"}},
                                      QJsonObject{{"start", 48}, {"end", 72}, {"mouth", "X"}}};
            project->updateClip(clip, "Test cues");
            project->setItems("dialogue",
                              QJsonArray{QJsonObject{{"id", Studio::uid()},
                                                     {"scene_id", project->sceneId()},
                                                     {"speaker_id", rig.value("id")},
                                                     {"english", "The sunset is beautiful."},
                                                     {"burmese", QStringLiteral("နေဝင်တာ လှတယ်။")},
                                                     {"locale", "my-MM"},
                                                     {"audio_asset", audio.value("id")},
                                                     {"clip_id", clip.value("id")}}},
                              "Test dialogue");
        }
    }
    else
        project->setItems("assets", assets, "Test assets");
    auto result = a;
    result["id"] = Studio::uid();
    result["name"] = "test-generation.png";
    result["provenance"] = QJsonObject{{"prompt", "Test sunset"}, {"seed", 42}};
    project->setItems("assets", Studio::replace(project->items("assets"), result), "Test generation result");
    project->save();
    QSettings().setValue("recentProjects", QStringList{QDir(project->directory()).filePath("project.json")});
    if (!screenshots.isEmpty())
        QDir().mkpath(screenshots);
    navigation->setCurrentRow(1);
    int page = 0;
    QTimer timer;
    QObject::connect(
        &timer, &QTimer::timeout, &window,
        [&]
        {
            if (page > 0 && !screenshots.isEmpty())
                window.grab().save(
                    QDir(screenshots).filePath(QString("%1.png").arg(page - 1, 2, 10, QChar('0'))));
            if (page == navigation->count())
            {
                project->save();
                app.exit(0);
                return;
            }
            navigation->setCurrentRow(page++);
            if (!navigation->currentItem())
            {
                app.exit(5);
                return;
            }
        });
    timer.start(250);
    return app.exec();
}
