#pragma once
#include "ui/mainwindow.h"
#include "ui/widgets/studioicons.h"
#include "services/tools.h"
#include <QtWidgets>
#include <QMediaDevices>
#include <QAudioDevice>
#include <QtMath>
#include <QImageReader>
#include <QCryptographicHash>
#include <QSysInfo>
#include <QRegularExpression>
#include <QMediaFormat>
#include <QSettings>
#include <QStandardPaths>
#include <QJsonDocument>
#include <QStorageInfo>
#include <QDir>
#include <QFileInfo>
#include <QDateTime>
#include <QDesktopServices>
#include <QtConcurrent>
namespace Studio
{
inline QPushButton *button(QLayout *layout, const QString &text, const QObject *receiver,
                           std::function<void()> action, bool primary = false)
{
    auto *b = new QPushButton(text);
    if (primary)
        b->setObjectName("primary");
    b->setIcon(actionIcon(text, primary));
    b->setIconSize(QSize(16, 16));
    layout->addWidget(b);
    QObject::connect(b, &QPushButton::clicked, receiver, std::move(action));
    return b;
}
inline QVBoxLayout *card(QLayout *parent, const QString &title = {}, int stretch = 0)
{
    auto *frame = new QFrame;
    frame->setObjectName("panel");
    auto *layout = new QVBoxLayout(frame);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(9);
    if (!title.isEmpty())
    {
        auto *label = new QLabel(title);
        label->setObjectName("sectionTitle");
        layout->addWidget(label);
    }
    if (auto *box = qobject_cast<QBoxLayout *>(parent))
        box->addWidget(frame, stretch);
    else
        parent->addWidget(frame);
    return layout;
}
inline QLabel *previewLabel(const QString &text, int minimumHeight = 120)
{
    auto *label = new QLabel(text);
    label->setObjectName("preview");
    label->setAlignment(Qt::AlignCenter);
    label->setWordWrap(true);
    label->setMinimumHeight(minimumHeight);
    label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    return label;
}
inline QString durationText(double duration)
{
    auto ms = qMax<qint64>(0, qRound64(duration * 1000));
    return QString("%1:%2.%3")
        .arg(ms / 60000, 2, 10, QChar('0'))
        .arg((ms / 1000) % 60, 2, 10, QChar('0'))
        .arg(ms % 1000, 3, 10, QChar('0'));
}
inline QHBoxLayout *row(QVBoxLayout *layout)
{
    auto *r = new QHBoxLayout;
    layout->addLayout(r);
    return r;
}
inline QImage mediaImage(const QString &path, const QString &kind, QSize size)
{
    if (!QFileInfo::exists(path))
        return {};
    if (kind == "image")
    {
        QImageReader reader(path);
        reader.setAutoTransform(true);
        if (reader.size().isValid())
            reader.setScaledSize(reader.size().scaled(size, Qt::KeepAspectRatio));
        return reader.read();
    }
    QStringList args{"-v", "error", "-i", path};
    if (kind == "audio")
        args << "-filter_complex"
             << QString("showwavespic=s=%1x%2:colors=0xa58cf1").arg(size.width()).arg(size.height());
    else
        args << "-vf"
             << QString("scale=%1:%2:force_original_aspect_ratio=decrease")
                    .arg(size.width())
                    .arg(size.height());
    args << "-frames:v" << "1" << "-f" << "image2pipe" << "-vcodec" << "png" << "-";
    QImage image;
    auto result = runProcess(executable("ffmpeg"), args, 20000);
    if (result.ok)
        image.loadFromData(result.output);
    return image;
}
inline void setCardIcon(QListWidget *list, QListWidgetItem *item, const QString &path, const QString &kind)
{
    item->setIcon(studioIcon(kind == "audio"   ? "audio"
                             : kind == "video" ? "video"
                                               : "image",
                             QColor("#a58cf1")));
    if (!QFileInfo::exists(path))
        return;
    const auto key = QString::fromLatin1(
        QCryptographicHash::hash(
            (path + QString::number(QFileInfo(path).lastModified().toMSecsSinceEpoch())).toUtf8(),
            QCryptographicHash::Sha256)
            .toHex());
    const auto cache =
        QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation)).filePath("thumbnails");
    QDir().mkpath(cache);
    const auto file = QDir(cache).filePath(key + ".png");
    const auto id = item->data(Qt::UserRole).toString();
    QPixmap saved(file);
    if (!saved.isNull())
    {
        item->setIcon(QIcon(saved));
        return;
    }
    auto *watcher = new QFutureWatcher<QImage>(list);
    QObject::connect(watcher, &QFutureWatcher<QImage>::finished, list,
                     [list, watcher, id]
                     {
                         auto image = watcher->result();
                         watcher->deleteLater();
                         if (image.isNull())
                             return;
                         for (int i = 0; i < list->count(); ++i)
                             if (list->item(i)->data(Qt::UserRole).toString() == id)
                             {
                                 list->item(i)->setIcon(QIcon(QPixmap::fromImage(image)));
                                 break;
                             }
                     });
    watcher->setFuture(QtConcurrent::run(
        [path, kind, file]
        {
            auto image = mediaImage(path, kind, {320, 180});
            if (!image.isNull())
                image.save(file);
            return image;
        }));
}
inline void configureCards(QListWidget *list, QSize iconSize, QSize gridSize)
{
    list->setViewMode(QListView::IconMode);
    list->setResizeMode(QListView::Adjust);
    list->setMovement(QListView::Static);
    list->setIconSize(iconSize);
    list->setGridSize(gridSize);
    list->setWordWrap(true);
    list->setSpacing(6);
    list->setSelectionMode(QAbstractItemView::SingleSelection);
}
inline void previewMedia(QObject *owner, QLabel *label, const QString &path, const QString &kind)
{
    if (label->property("mediaPath").toString() == path &&
        (label->property("mediaLoading").toBool() || !label->pixmap().isNull()))
        return;
    label->clear();
    label->setProperty("mediaPath", path);
    label->setProperty("mediaLoading", false);
    if (!QFileInfo::exists(path))
    {
        label->setText(QObject::tr("Media unavailable"));
        return;
    }
    label->setProperty("mediaPath", path);
    label->setProperty("mediaLoading", true);
    auto *watcher = new QFutureWatcher<QImage>(owner);
    QObject::connect(watcher, &QFutureWatcher<QImage>::finished, label,
                     [watcher, label, path]
                     {
                         const auto image = watcher->result();
                         watcher->deleteLater();
                         if (label->property("mediaPath").toString() != path)
                             return;
                         label->setProperty("mediaLoading", false);
                         if (image.isNull())
                             label->setText(QObject::tr("Preview unavailable"));
                         else
                             label->setPixmap(QPixmap::fromImage(image).scaled(
                                 label->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
                     });
    watcher->setFuture(QtConcurrent::run(
        [path, kind]
        {
            QImage image;
            if (kind == "image")
            {
                QImageReader reader(path);
                reader.setAutoTransform(true);
                reader.setScaledSize(reader.size().scaled({480, 260}, Qt::KeepAspectRatio));
                return reader.read();
            }
            QStringList args{"-v", "error", "-i", path};
            if (kind == "audio")
                args << "-filter_complex" << "showwavespic=s=480x100:colors=0x42C7A3";
            else
                args << "-vf" << "scale=480:260:force_original_aspect_ratio=decrease";
            args << "-frames:v" << "1" << "-f" << "image2pipe" << "-vcodec" << "png" << "-";
            auto result = runProcess(executable("ffmpeg"), args, 20000);
            if (result.ok)
                image.loadFromData(result.output);
            return image;
        }));
}
} // namespace Studio
