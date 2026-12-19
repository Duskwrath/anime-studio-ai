#pragma once

#include <QObject>
#include <QJsonObject>
#include <QJsonArray>
#include <QUndoStack>
#include <QSize>

namespace Studio
{
QString uid();
QJsonObject findItem(const QJsonArray &items, const QString &id);
QJsonArray replace(const QJsonArray &items, const QJsonObject &item);
QJsonArray erase(const QJsonArray &items, const QString &id);

class Project : public QObject
{
    Q_OBJECT
  public:
    explicit Project(QObject *parent = nullptr);
    const QJsonObject &data() const
    {
        return m_data;
    }
    QString directory() const
    {
        return m_directory;
    }
    bool isOpen() const
    {
        return !m_directory.isEmpty();
    }
    int fps() const;
    QSize size() const;
    QJsonArray items(const QString &key) const;
    QJsonObject scene() const;
    QString sceneId() const
    {
        return m_sceneId;
    }
    int duration() const;
    int projectDuration() const;
    bool isDirty() const
    {
        return !m_undo.isClean() || m_jobDirty;
    }
    void recordJob(const QJsonObject &job);
    QString assetPath(const QString &id) const;
    QUndoStack *undo()
    {
        return &m_undo;
    }
    bool create(const QString &directory, const QString &title, QSize size, int fps, int seconds,
                QString *error);
    bool open(const QString &path, QString *error);
    bool save(QString *error = nullptr, bool autosave = false);
    bool saveAs(const QString &directory, QString *error);
    void selectScene(const QString &id);
    void commit(QJsonObject next, const QString &description);
    void setItems(const QString &key, const QJsonArray &items, const QString &description);
    void addScene(const QString &name, int seconds);
    void addTrack(const QString &name, const QString &kind, const QString &speaker = {});
    void addClip(const QString &track, const QString &asset, int start, int duration,
                 const QString &rig = {});
    void updateClip(QJsonObject clip, const QString &description);
    void splitClip(const QString &id, int frame);
    void removeClip(const QString &id);
    void apply(QJsonObject data);
    static bool writeJson(const QString &path, const QJsonObject &object, QString *error);
    static QString resolve(const QString &directory, const QJsonObject &asset);
  signals:
    void changed();
    void sceneChanged();
    void saved();
    void editRejected(const QString &reason);

  private:
    bool createFolders(QString *error);
    void updateIndex();
    bool validateClip(QJsonObject &clip);
    QJsonObject m_data;
    QString m_directory;
    QString m_sceneId;
    QUndoStack m_undo;
    bool m_jobDirty = false;
};
} // namespace Studio
