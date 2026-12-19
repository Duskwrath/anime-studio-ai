#include "project.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QUuid>
#include <QDateTime>
#include <algorithm>

namespace Studio
{
QString uid()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}
QJsonObject findItem(const QJsonArray &items, const QString &id)
{
    for (const auto &item : items)
        if (item.toObject().value("id").toString() == id)
            return item.toObject();
    return {};
}
QJsonArray replace(const QJsonArray &items, const QJsonObject &item)
{
    QJsonArray result;
    bool found = false;
    for (const auto &value : items)
    {
        if (value.toObject().value("id") == item.value("id"))
        {
            result.append(item);
            found = true;
        }
        else
            result.append(value);
    }
    if (!found)
        result.append(item);
    return result;
}
QJsonArray erase(const QJsonArray &items, const QString &id)
{
    QJsonArray result;
    for (const auto &v : items)
        if (v.toObject().value("id").toString() != id)
            result.append(v);
    return result;
}
class Change : public QUndoCommand
{
  public:
    Change(Project *project, QJsonObject before, QJsonObject after, const QString &name)
        : QUndoCommand(name), m_project(project), m_before(std::move(before)), m_after(std::move(after))
    {
    }
    void undo() override
    {
        m_project->apply(m_before);
    }
    void redo() override
    {
        m_project->apply(m_after);
    }

  private:
    Project *m_project;
    QJsonObject m_before, m_after;
};
Project::Project(QObject *parent) : QObject(parent) {}
int Project::fps() const
{
    return qMax(1, m_data.value("canvas").toObject().value("fps_num").toInt(24));
}
QSize Project::size() const
{
    const auto c = m_data.value("canvas").toObject();
    return {c.value("width").toInt(1280), c.value("height").toInt(720)};
}
QJsonArray Project::items(const QString &key) const
{
    return m_data.value(key).toArray();
}
QJsonObject Project::scene() const
{
    return findItem(items("scenes"), m_sceneId);
}
int Project::duration() const
{
    int total = scene().value("duration_frames").toInt(15 * fps());
    for (const auto &v : items("clips"))
    {
        auto c = v.toObject();
        if (c.value("scene_id").toString() == m_sceneId)
            total = qMax(total, c.value("start_frame").toInt() + c.value("duration_frames").toInt());
    }
    return total;
}
int Project::projectDuration() const
{
    int total = 0;
    for (const auto &v : items("scenes"))
    {
        const auto s = v.toObject();
        int length = s.value("duration_frames").toInt();
        for (const auto &cv : items("clips"))
        {
            const auto c = cv.toObject();
            if (c.value("scene_id") == s.value("id"))
                length = qMax(length, c.value("start_frame").toInt() + c.value("duration_frames").toInt());
        }
        total += length;
    }
    return total;
}
void Project::recordJob(const QJsonObject &job)
{
    m_data["jobs"] = replace(items("jobs"), job);
    m_jobDirty = true;
    save(nullptr, true);
    emit changed();
}
QString Project::resolve(const QString &directory, const QJsonObject &asset)
{
    const auto p = asset.value("path").toString();
    if (p.isEmpty())
        return {};
    if (QDir::isAbsolutePath(p))
        return p;
    const auto relative = QDir::cleanPath(p);
    if (relative == ".." || relative.startsWith("../"))
        return {};
    return QDir(directory).absoluteFilePath(relative);
}
QString Project::assetPath(const QString &id) const
{
    return resolve(m_directory, findItem(items("assets"), id));
}
bool Project::createFolders(QString *error)
{
    for (const auto &name : {"assets", "audio", "rigs", "generated", "exports", "autosave", "logs"})
    {
        if (!QDir(m_directory).mkpath(name))
        {
            if (error)
                *error = tr("Cannot create project folders.");
            return false;
        }
    }
    return true;
}
bool Project::create(const QString &directory, const QString &title, QSize size, int rate, int seconds,
                     QString *error)
{
    if (title.trimmed().isEmpty() || !size.isValid() || rate <= 0 || seconds <= 0 ||
        QFileInfo::exists(QDir(directory).filePath("project.json")))
    {
        if (error)
            *error = tr("Invalid project settings or project already exists.");
        return false;
    }
    m_directory = QDir(directory).absolutePath();
    if (!createFolders(error))
    {
        m_directory.clear();
        return false;
    }
    m_sceneId = uid();
    const QJsonObject s{
        {"id", m_sceneId}, {"name", "Scene 01"}, {"duration_frames", seconds * rate}, {"description", ""}};
    m_data = {
        {"schema_version", 1},
        {"project_id", uid()},
        {"title", title},
        {"canvas",
         QJsonObject{{"width", size.width()}, {"height", size.height()}, {"fps_num", rate}, {"fps_den", 1}}},
        {"audio", QJsonObject{{"sample_rate", 48000}}},
        {"scenes", QJsonArray{s}},
        {"assets", QJsonArray{}},
        {"characters", QJsonArray{}},
        {"dialogue", QJsonArray{}},
        {"clips", QJsonArray{}},
        {"jobs", QJsonArray{}}};
    QJsonArray tracks;
    for (const auto &pair :
         {qMakePair("Background", "visual"), qMakePair("Characters", "character"),
          qMakePair("Props", "visual"), qMakePair("Dialogue", "dialogue"), qMakePair("Ambience", "audio"),
          qMakePair("Music", "audio"), qMakePair("Subtitles", "subtitle")})
        tracks.append(QJsonObject{{"id", uid()},
                                  {"scene_id", m_sceneId},
                                  {"name", pair.first},
                                  {"kind", pair.second},
                                  {"visible", true},
                                  {"muted", false},
                                  {"locked", false},
                                  {"solo", false}});
    m_data["tracks"] = tracks;
    m_undo.clear();
    if (!save(error))
        return false;
    emit changed();
    return true;
}
bool Project::open(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        if (error)
            *error = file.errorString();
        return false;
    }
    QJsonParseError parse;
    const auto document = QJsonDocument::fromJson(file.readAll(), &parse);
    const auto data = document.object();
    if (parse.error != QJsonParseError::NoError || data.value("schema_version").toInt() != 1 ||
        data.value("scenes").toArray().isEmpty())
    {
        if (error)
            *error = tr("Invalid or unsupported project manifest.");
        return false;
    }
    m_directory = QFileInfo(path).absolutePath();
    if (QFileInfo(m_directory).fileName() == "autosave")
        m_directory = QFileInfo(m_directory).absolutePath();
    m_data = data;
    m_sceneId = data.value("active_scene").toString();
    if (findItem(items("scenes"), m_sceneId).isEmpty())
        m_sceneId = items("scenes").first().toObject().value("id").toString();
    auto jobs = items("jobs");
    for (qsizetype i = 0; i < jobs.size(); ++i)
    {
        auto j = jobs[i].toObject();
        if (QStringList{"Running", "Queued", "Verifying"}.contains(j.value("state").toString()))
        {
            j["state"] = "Interrupted";
            jobs[i] = j;
        }
    }
    m_data["jobs"] = jobs;
    m_undo.clear();
    m_jobDirty = false;
    m_undo.setClean();
    emit changed();
    return true;
}
bool Project::writeJson(const QString &path, const QJsonObject &object, QString *error)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(object).toJson()) < 0 || !file.commit())
    {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}
bool Project::save(QString *error, bool autosave)
{
    if (!isOpen() || !createFolders(error))
        return false;
    const auto path = QDir(m_directory).filePath(autosave ? "autosave/recovery.json" : "project.json");
    if (QFileInfo::exists(path))
    {
        QFile old(path);
        if (old.open(QIODevice::ReadOnly))
        {
            QSaveFile previous(
                QDir(m_directory)
                    .filePath(autosave ? "autosave/previous-recovery.json" : "autosave/previous.json"));
            if (previous.open(QIODevice::WriteOnly))
            {
                previous.write(old.readAll());
                previous.commit();
            }
        }
    }
    m_data["active_scene"] = m_sceneId;
    if (!writeJson(path, m_data, error))
        return false;
    if (!autosave)
    {
        updateIndex();
        m_undo.setClean();
        m_jobDirty = false;
        emit saved();
    }
    return true;
}
bool Project::saveAs(const QString &directory, QString *error)
{
    if (!isOpen() || QFileInfo::exists(QDir(directory).filePath("project.json")))
    {
        if (error)
            *error = tr("Choose a new project directory.");
        return false;
    }
    const auto original = m_directory;
    m_directory = QDir(directory).absolutePath();
    if (!createFolders(error))
    {
        m_directory = original;
        return false;
    }
    for (const auto &v : items("assets"))
    {
        const auto a = v.toObject();
        const auto path = a.value("path").toString();
        if (QDir::isAbsolutePath(path))
            continue;
        const auto cleaned = QDir::cleanPath(path);
        if (cleaned == ".." || cleaned.startsWith("../"))
        {
            if (error)
                *error = tr("Invalid asset path in project.");
            m_directory = original;
            return false;
        }
        const auto dest = QDir(m_directory).filePath(cleaned);
        QDir().mkpath(QFileInfo(dest).absolutePath());
        if (!QFile::copy(QDir(original).filePath(path), dest))
        {
            if (error)
                *error = tr("Cannot copy %1").arg(path);
            m_directory = original;
            return false;
        }
    }
    const auto originalId = m_data.value("project_id");
    m_data["project_id"] = uid();
    if (!save(error))
    {
        m_data["project_id"] = originalId;
        m_directory = original;
        return false;
    }
    m_undo.clear();
    emit changed();
    return true;
}
void Project::updateIndex()
{
    const auto connection = uid();
    {
        auto db = QSqlDatabase::addDatabase("QSQLITE", connection);
        db.setDatabaseName(QDir(m_directory).filePath("index.sqlite3"));
        if (db.open())
        {
            QSqlQuery q(db);
            q.exec("CREATE TABLE IF NOT EXISTS assets (id TEXT PRIMARY KEY, json TEXT)");
            q.exec("CREATE TABLE IF NOT EXISTS jobs (id TEXT PRIMARY KEY, json TEXT)");
            db.transaction();
            for (const auto &key : {QString("assets"), QString("jobs")})
            {
                q.exec("DELETE FROM " + key);
                q.prepare("INSERT INTO " + key + " VALUES (?, ?)");
                for (const auto &v : items(key))
                {
                    q.bindValue(0, v.toObject().value("id").toString());
                    q.bindValue(
                        1, QString::fromUtf8(QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact)));
                    q.exec();
                }
            }
            db.commit();
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(connection);
}
void Project::selectScene(const QString &id)
{
    if (!findItem(items("scenes"), id).isEmpty() && m_sceneId != id)
    {
        m_sceneId = id;
        emit sceneChanged();
    }
}
void Project::apply(QJsonObject data)
{
    data["jobs"] = m_data.value("jobs");
    m_data = std::move(data);
    if (scene().isEmpty() && !items("scenes").isEmpty())
        m_sceneId = items("scenes").first().toObject().value("id").toString();
    emit changed();
}
void Project::commit(QJsonObject next, const QString &description)
{
    if (next != m_data)
        m_undo.push(new Change(this, m_data, std::move(next), description));
}
void Project::setItems(const QString &key, const QJsonArray &values, const QString &description)
{
    auto next = m_data;
    next[key] = values;
    commit(next, description);
}
void Project::addScene(const QString &name, int seconds)
{
    auto next = m_data;
    auto scenes = items("scenes");
    const auto id = uid();
    scenes.append(QJsonObject{{"id", id}, {"name", name}, {"duration_frames", seconds * fps()}});
    next["scenes"] = scenes;
    auto tracks = items("tracks");
    for (const auto &pair :
         {qMakePair("Background", "visual"), qMakePair("Characters", "character"),
          qMakePair("Props", "visual"), qMakePair("Dialogue", "dialogue"), qMakePair("Ambience", "audio"),
          qMakePair("Music", "audio"), qMakePair("Subtitles", "subtitle")})
        tracks.append(QJsonObject{
            {"id", uid()}, {"scene_id", id}, {"name", pair.first}, {"kind", pair.second}, {"visible", true}});
    next["tracks"] = tracks;
    commit(next, tr("Add scene"));
    selectScene(id);
}
void Project::addTrack(const QString &name, const QString &kind, const QString &speaker)
{
    auto tracks = items("tracks");
    tracks.append(QJsonObject{{"id", uid()},
                              {"scene_id", m_sceneId},
                              {"name", name},
                              {"kind", kind},
                              {"speaker_id", speaker},
                              {"visible", true}});
    setItems("tracks", tracks, tr("Add track"));
}
bool Project::validateClip(QJsonObject &clip)
{
    auto track = findItem(items("tracks"), clip.value("track_id").toString());
    if (track.isEmpty() || track.value("locked").toBool() ||
        track.value("scene_id") != clip.value("scene_id"))
    {
        emit editRejected(tr("Track is locked or unavailable."));
        return false;
    }
    int start = qMax(0, clip.value("start_frame").toInt()),
        source = qMax(0, clip.value("source_in_frame").toInt()),
        length = qMax(1, clip.value("duration_frames").toInt());
    const auto asset = findItem(items("assets"), clip.value("asset_id").toString());
    if (asset.value("kind") == "video" || asset.value("kind") == "audio")
    {
        const int maximum = qMax(1, qRound(asset.value("duration").toDouble() * fps()));
        source = qMin(source, maximum - 1);
        length = qMin(length, maximum - source);
    }
    if (track.value("kind") == "dialogue")
    {
        for (const auto &v : items("clips"))
        {
            const auto other = v.toObject();
            if (other.value("id") == clip.value("id") || other.value("track_id") != clip.value("track_id"))
                continue;
            const int a = other.value("start_frame").toInt(), b = a + other.value("duration_frames").toInt();
            if (start < b && start + length > a)
            {
                emit editRejected(tr("Dialogue clips on the same speaker track cannot overlap."));
                return false;
            }
        }
    }
    clip["start_frame"] = start;
    clip["source_in_frame"] = source;
    clip["duration_frames"] = length;
    return true;
}
void Project::addClip(const QString &track, const QString &asset, int start, int duration, const QString &rig)
{
    QJsonObject clip{{"id", uid()},
                     {"scene_id", m_sceneId},
                     {"track_id", track},
                     {"asset_id", asset},
                     {"rig_id", rig},
                     {"start_frame", start},
                     {"duration_frames", duration},
                     {"source_in_frame", 0},
                     {"x", 0.0},
                     {"y", 0.0},
                     {"scale", 1.0},
                     {"rotation", 0.0},
                     {"opacity", 1.0},
                     {"gain", 1.0}};
    if (validateClip(clip))
        setItems("clips", replace(items("clips"), clip), tr("Add clip"));
}
void Project::updateClip(QJsonObject clip, const QString &description)
{
    const auto old = findItem(items("clips"), clip.value("id").toString());
    if (old.isEmpty() || findItem(items("tracks"), old.value("track_id").toString()).value("locked").toBool())
        return;
    if (!validateClip(clip))
        return;
    const int shift = clip.value("source_in_frame").toInt() - old.value("source_in_frame").toInt();
    if (shift && clip.value("keyframes") == old.value("keyframes"))
    {
        QJsonArray keys;
        for (const auto &v : clip.value("keyframes").toArray())
        {
            auto key = v.toObject();
            key["frame"] = key.value("frame").toInt() - shift;
            keys.append(key);
        }
        clip["keyframes"] = keys;
    }
    setItems("clips", replace(items("clips"), clip), description);
}
void Project::splitClip(const QString &id, int frame)
{
    auto clip = findItem(items("clips"), id);
    if (clip.isEmpty() ||
        findItem(items("tracks"), clip.value("track_id").toString()).value("locked").toBool())
        return;
    const int start = clip.value("start_frame").toInt(), length = clip.value("duration_frames").toInt();
    const int cut = frame - start;
    if (cut <= 0 || cut >= length)
        return;
    auto right = clip;
    right["id"] = uid();
    right["start_frame"] = frame;
    right["duration_frames"] = length - cut;
    right["source_in_frame"] = clip.value("source_in_frame").toInt() + cut;
    QJsonArray rightKeys;
    for (const auto &v : clip.value("keyframes").toArray())
    {
        auto key = v.toObject();
        key["frame"] = key.value("frame").toInt() - cut;
        rightKeys.append(key);
    }
    right["keyframes"] = rightKeys;
    clip["duration_frames"] = cut;
    setItems("clips", replace(replace(items("clips"), clip), right), tr("Split clip"));
}
void Project::removeClip(const QString &id)
{
    auto clip = findItem(items("clips"), id);
    if (!clip.isEmpty() &&
        !findItem(items("tracks"), clip.value("track_id").toString()).value("locked").toBool())
        setItems("clips", erase(items("clips"), id), tr("Remove clip"));
}
} // namespace Studio
