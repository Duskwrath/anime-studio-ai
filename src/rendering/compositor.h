#pragma once
#include <QImage>
#include <QJsonObject>
#include <QCache>
#include <atomic>
#include <functional>
namespace Studio
{
class Compositor
{
  public:
    QImage frame(const QJsonObject &project, const QString &directory, const QString &scene, int frame,
                 QSize output);
    static QString mouthAt(const QJsonObject &project, const QString &scene, const QString &rig, int frame);

  private:
    QImage load(const QString &path, QSize size, double seconds = -1);
    QCache<QString, QImage> m_cache{256 * 1024};
};
struct ExportRequest
{
    QJsonObject project;
    QString directory, scene, output;
    QSize size;
    int first = 0, count = 0, quality = 20;
};
QString exportMovie(const ExportRequest &request, std::atomic_bool &cancel,
                    const std::function<void(int)> &progress);
} // namespace Studio
