#include "tools.h"
#include "domain/project.h"
#include <QProcess>
#include <QStandardPaths>
#include <QFileInfo>
#include <QFile>
#include <QDir>
#include <QCryptographicHash>
#include <QImageReader>
#include <QJsonDocument>
#include <QDateTime>
#include <QStorageInfo>
#include <QSysInfo>
#include <QRegularExpression>
#include <QLibrary>
#include <QThread>
#if __has_include(<vulkan/vulkan.h>)
#include <vulkan/vulkan.h>
#endif

namespace Studio
{
QString executable(const QString &name)
{
    const auto custom = QSettings().value("engines/" + name).toString();
    return custom.isEmpty() ? QStandardPaths::findExecutable(name) : custom;
}
ProcessResult runProcess(const QString &program, const QStringList &arguments, int timeout)
{
    if (program.isEmpty())
        return {false, {}, QObject::tr("Executable not found.")};
    QProcess process;
    process.start(program, arguments);
    if (!process.waitForStarted(5000))
        return {false, {}, process.errorString()};
    if (!process.waitForFinished(timeout))
    {
        process.kill();
        process.waitForFinished(3000);
        return {false, {}, QObject::tr("Process timed out: %1").arg(program)};
    }
    return {process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0,
            process.readAllStandardOutput(), QString::fromUtf8(process.readAllStandardError())};
}
QJsonObject probeMedia(const QString &path, QString *error)
{
    QImageReader reader(path);
    reader.setAutoTransform(true);
    if (reader.canRead())
    {
        auto s = reader.size();
        const int orientation = int(reader.transformation());
        if (orientation & 4)
            s.transpose();
        return {{"kind", "image"},
                {"width", s.width()},
                {"height", s.height()},
                {"duration", 0},
                {"orientation", orientation}};
    }
    auto result = runProcess(executable("ffprobe"),
                             {"-v", "error", "-show_streams", "-show_format", "-of", "json", path});
    if (!result.ok)
    {
        if (error)
            *error = QObject::tr("Cannot inspect media: %1").arg(result.error);
        return {};
    }
    const auto root = QJsonDocument::fromJson(result.output).object();
    QJsonObject media;
    bool audio = false;
    for (const auto &stream : root.value("streams").toArray())
    {
        auto s = stream.toObject();
        const auto type = s.value("codec_type").toString();
        if (type == "video" && !s.value("disposition").toObject().value("attached_pic").toInt())
        {
            media["kind"] = "video";
            media["width"] = s.value("width");
            media["height"] = s.value("height");
            media["fps"] = s.value("avg_frame_rate");
            int rotation = s.value("tags").toObject().value("rotate").toString().toInt();
            for (auto data : s.value("side_data_list").toArray())
                if (data.toObject().contains("rotation"))
                    rotation = data.toObject().value("rotation").toInt();
            media["rotation"] = rotation;
            if (qAbs(rotation) % 180 == 90)
            {
                media["width"] = s.value("height");
                media["height"] = s.value("width");
            }
        }
        if (type == "audio")
        {
            audio = true;
            media["sample_rate"] = s.value("sample_rate").toString().toInt();
            media["channels"] = s.value("channels");
        }
    }
    if (media.isEmpty() && audio)
        media["kind"] = "audio";
    if (media.isEmpty())
    {
        if (error)
            *error = QObject::tr("Unsupported media type.");
        return {};
    }
    media["has_audio"] = audio;
    media["duration"] = root.value("format").toObject().value("duration").toString().toDouble();
    return media;
}
QJsonObject importMedia(const QString &directory, const QString &path, bool link,
                        const QJsonObject &provenance, QString *error)
{
    auto asset = probeMedia(path, error);
    if (asset.isEmpty())
        return {};
    QFile source(path);
    if (!source.open(QIODevice::ReadOnly))
    {
        if (error)
            *error = source.errorString();
        return {};
    }
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&source))
    {
        if (error)
            *error = source.errorString();
        return {};
    }
    const auto id = uid();
    const QFileInfo info(path);
    QString destination = info.absoluteFilePath();
    if (!link)
    {
        const auto folder =
            asset.value("kind") == "audio" ? "audio" : (provenance.isEmpty() ? "assets" : "generated");
        const auto relative = QString("%1/%2_%3").arg(folder, id, info.fileName());
        destination = QDir(directory).filePath(relative);
        if (!QDir().mkpath(QFileInfo(destination).absolutePath()) || !QFile::copy(path, destination))
        {
            if (error)
                *error = QObject::tr("Cannot copy media into project.");
            return {};
        }
        asset["path"] = relative;
    }
    else
        asset["path"] = destination;
    asset["id"] = id;
    asset["name"] = info.fileName();
    asset["source"] = info.absoluteFilePath();
    asset["sha256"] = QString::fromLatin1(hash.result().toHex());
    asset["bytes"] = double(info.size());
    asset["created"] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    asset["provenance"] = provenance;
    return asset;
}
QString modelDirectory()
{
    auto path = QSettings().value("paths/models").toString();
    if (path.isEmpty())
        path = QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath("models");
    return path;
}
QJsonArray modelCatalog()
{
    QFile manifest(":/resources/model-manifest.json");
    QJsonArray result;
    if (manifest.open(QIODevice::ReadOnly))
    {
        for (const auto &v :
             QJsonDocument::fromJson(manifest.readAll()).object().value("components").toArray())
        {
            auto m = v.toObject();
            m["source"] = m.value("repo");
            m["path"] = QDir(modelDirectory())
                            .filePath(m.value("sha256").toString().left(12) + "-" +
                                      QFileInfo(m.value("file").toString()).fileName());
            m["recommended"] = true;
            result.append(m);
        }
    }
    for (const auto &v : QJsonDocument::fromJson(QSettings().value("models/catalog").toByteArray()).array())
    {
        auto m = v.toObject();
        auto id = m.value("id").toString();
        if (id.isEmpty())
            continue;
        auto old = findItem(result, id);
        if (!old.isEmpty())
        {
            for (auto it = m.begin(); it != m.end(); ++it)
                old[it.key()] = it.value();
            m = old;
        }
        result = replace(result, m);
    }
    return result;
}
QJsonObject hardwareReport()
{
    QJsonObject report;
    report["cpu"] = QSysInfo::currentCpuArchitecture();
    report["gpu"] = QObject::tr("Not identified");
    report["vulkan"] = QObject::tr("Unavailable");
    QFile cpu("/proc/cpuinfo");
    if (cpu.open(QIODevice::ReadOnly))
    {
        auto match = QRegularExpression(QStringLiteral("model name\\s*:\\s*([^\\n]+)"))
                         .match(QString::fromUtf8(cpu.readAll()));
        if (match.hasMatch())
            report["cpu"] = match.captured(1);
    }
    report["threads"] = QThread::idealThreadCount();
    QFile mem("/proc/meminfo");
    if (mem.open(QIODevice::ReadOnly))
    {
        for (const auto &line : QString::fromUtf8(mem.readAll()).split('\n'))
        {
            if (line.startsWith("MemTotal:"))
                report["ram_total"] = line.simplified().split(' ').value(1).toDouble() / 1048576.;
            if (line.startsWith("MemAvailable:"))
                report["ram_available"] = line.simplified().split(' ').value(1).toDouble() / 1048576.;
        }
    }
    QStorageInfo disk(QDir::homePath());
    report["disk_free"] = disk.bytesAvailable() / 1073741824.;
    report["disk_total"] = disk.bytesTotal() / 1073741824.;
#if __has_include(<vulkan/vulkan.h>)
    QLibrary library(QStringLiteral("vulkan"), 1);
    auto create = reinterpret_cast<PFN_vkCreateInstance>(library.resolve("vkCreateInstance"));
    auto destroy = reinterpret_cast<PFN_vkDestroyInstance>(library.resolve("vkDestroyInstance"));
    auto enumerate =
        reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(library.resolve("vkEnumeratePhysicalDevices"));
    auto properties =
        reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(library.resolve("vkGetPhysicalDeviceProperties"));
    if (create && destroy && enumerate && properties)
    {
        VkApplicationInfo appInfo{};
        appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        appInfo.pApplicationName = "Anime Studio AI";
        appInfo.apiVersion = VK_API_VERSION_1_0;
        VkInstanceCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        info.pApplicationInfo = &appInfo;
        VkInstance instance = VK_NULL_HANDLE;
        if (create(&info, nullptr, &instance) == VK_SUCCESS)
        {
            uint32_t count = 0;
            if (enumerate(instance, &count, nullptr) == VK_SUCCESS && count > 0 && count < 64)
            {
                QList<VkPhysicalDevice> devices(count);
                if (enumerate(instance, &count, devices.data()) == VK_SUCCESS)
                {
                    VkPhysicalDeviceProperties selected{};
                    bool found = false;
                    for (auto device : devices)
                    {
                        VkPhysicalDeviceProperties candidate{};
                        properties(device, &candidate);
                        if (!found || ((selected.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU) &&
                                       (candidate.deviceType != VK_PHYSICAL_DEVICE_TYPE_CPU)))
                        {
                            selected = candidate;
                            found = true;
                        }
                    }
                    if (found)
                    {
                        report["gpu"] = QString::fromUtf8(selected.deviceName);
                        report["vulkan"] = QString("%1.%2.%3")
                                               .arg(VK_API_VERSION_MAJOR(selected.apiVersion))
                                               .arg(VK_API_VERSION_MINOR(selected.apiVersion))
                                               .arg(VK_API_VERSION_PATCH(selected.apiVersion));
                        report["driver_version"] = QString::number(selected.driverVersion);
                        report["software_device"] = selected.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU;
                    }
                }
            }
            destroy(instance, nullptr);
        }
    }
#endif
    if (report.value("gpu").toString() == QObject::tr("Not identified"))
    {
        auto pci = runProcess(executable("lspci"), {"-nn"}, 2000);
        for (const auto &line : QString::fromUtf8(pci.output).split('\n'))
            if (line.contains("VGA compatible controller") || line.contains("Display controller"))
            {
                report["gpu"] = line.section(": ", 1);
                break;
            }
    }
    return report;
}
QString diagnostics()
{
    const auto hardware = hardwareReport();
    QStringList lines{QString("GPU: %1").arg(hardware.value("gpu").toString()),
                      QString("Vulkan: %1").arg(hardware.value("vulkan").toString()),
                      QString("CPU: %1").arg(hardware.value("cpu").toString()), QSysInfo::prettyProductName(),
                      QString("Qt %1 · %2").arg(qVersion(), QSysInfo::currentCpuArchitecture())};
    QFile mem("/proc/meminfo");
    if (mem.open(QIODevice::ReadOnly))
    {
        const auto text = QString::fromUtf8(mem.readAll());
        for (const auto &line : text.split('\n'))
            if (line.startsWith("MemTotal:") || line.startsWith("MemAvailable:"))
                lines << line;
    }
    QFile status("/proc/self/status");
    if (status.open(QIODevice::ReadOnly))
        for (const auto &line : QString::fromUtf8(status.readAll()).split('\n'))
            if (line.startsWith("VmRSS:"))
                lines << line;
    lines << QString("Free disk: %1 GiB")
                 .arg(QStorageInfo(QDir::homePath()).bytesAvailable() / 1073741824.0, 0, 'f', 1);
    for (const auto &name : {"ffmpeg", "ffprobe", "rhubarb", "sd-cli", "vulkaninfo", "python3", "espeak-ng"})
    {
        const auto path = executable(name);
        lines << QString("%1: %2").arg(name, path.isEmpty() ? "Unavailable" : path);
    }
    return lines.join('\n');
}
QString engineHelp(const QString &program)
{
    auto r = runProcess(program, {"--help"}, 10000);
    return QString::fromUtf8(r.output) + r.error;
}
QStringList diffusionArguments(const QJsonObject &p, const QString &output, const QString &help,
                               QString *error)
{
    const bool video = p.value("mode").toString() != "image";
    const bool reference = p.value("mode").toString() == "reference";
    auto fail = [&](const QString &message)
    {
        if (error)
            *error = message;
        return QStringList{};
    };
    if (!QFileInfo::exists(p.value("model").toString()))
        return fail(QObject::tr("Choose an installed model."));
    if (p.value("prompt").toString().trimmed().isEmpty())
        return fail(QObject::tr("Enter a prompt."));
    const int w = p.value("width").toInt(), h = p.value("height").toInt(), frames = p.value("frames").toInt();
    if (w < 64 || h < 64 || w % (video ? 16 : 8) || h % (video ? 16 : 8) ||
        (video && (frames < 5 || (frames - 1) % 4)))
        return fail(QObject::tr("Invalid dimensions or video frame count (4n+1)."));
    QStringList args;
    if (video)
    {
        for (const auto &flag :
             {"vid_gen", "--diffusion-model", "--t5xxl", "--vae", "--video-frames", "--fps"})
            if (!help.contains(flag))
                return fail(QObject::tr("Installed engine does not advertise %1.").arg(flag));
        if (!QFileInfo::exists(p.value("encoder").toString()) ||
            !QFileInfo::exists(p.value("vae").toString()))
            return fail(QObject::tr("Wan video requires matching encoder and VAE files."));
        args << "-M" << "vid_gen" << "--diffusion-model" << p.value("model").toString() << "--t5xxl"
             << p.value("encoder").toString() << "--vae" << p.value("vae").toString() << "--video-frames"
             << QString::number(frames) << "--fps" << QString::number(p.value("fps").toInt(16));
        if (reference)
        {
            const QString ref = p.value("reference").toString();
            if (!QFileInfo::exists(ref))
                return fail(QObject::tr("Choose a reference image."));
            if (!help.contains("--init-img") && !help.contains("--init-image") && !help.contains("-i,"))
                return fail(QObject::tr("Engine does not advertise reference image conditioning."));
            args << "-i" << ref;
        }
    }
    else
    {
        if (!help.contains("--model"))
            return fail(QObject::tr("Engine does not advertise image model support."));
        args << "-m" << p.value("model").toString();
    }
    args << "-p" << p.value("prompt").toString() << "-W" << QString::number(w) << "-H" << QString::number(h)
         << "--steps" << QString::number(p.value("steps").toInt()) << "-s"
         << QString::number(p.value("seed").toInt()) << "-o" << output;
    if (help.contains("--cfg-scale"))
        args << "--cfg-scale" << QString::number(p.value("cfg").toDouble());
    if (help.contains("--negative-prompt") && !p.value("negative").toString().isEmpty())
        args << "-n" << p.value("negative").toString();
    if (help.contains("--sampling-method"))
        args << "--sampling-method" << p.value("sampler").toString("euler");
    if (video && p.value("low_memory").toBool(true) && help.contains("--vae-tiling"))
        args << "--vae-tiling";
    if (video && p.value("low_memory").toBool(true) && help.contains("--offload-to-cpu"))
        args << "--offload-to-cpu";
    return args;
}
} // namespace Studio
