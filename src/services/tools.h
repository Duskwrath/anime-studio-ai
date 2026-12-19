#pragma once
#include <QJsonObject>
#include <QJsonArray>
#include <QStringList>
#include <QSettings>
namespace Studio
{
struct ProcessResult
{
    bool ok = false;
    QByteArray output;
    QString error;
};
QString executable(const QString &name);
ProcessResult runProcess(const QString &program, const QStringList &arguments, int timeout = 30000);
QJsonObject probeMedia(const QString &path, QString *error = nullptr);
QJsonObject importMedia(const QString &directory, const QString &path, bool link,
                        const QJsonObject &provenance, QString *error);
QString diagnostics();
QJsonObject hardwareReport();
QString modelDirectory();
QJsonArray modelCatalog();
QString engineHelp(const QString &program);
QStringList diffusionArguments(const QJsonObject &parameters, const QString &output, const QString &help,
                               QString *error);
} // namespace Studio
