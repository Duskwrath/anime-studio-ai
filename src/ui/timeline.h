#pragma once
#include <QGraphicsView>
#include <QJsonObject>
#include <QHash>
#include <QSet>
#include <QImage>
namespace Studio
{
class Project;
class Timeline : public QGraphicsView
{
    Q_OBJECT
  public:
    explicit Timeline(Project *project, QWidget *parent = nullptr);
    void refresh();
    void setFrame(int frame);
    void setZoom(double zoom);
    void fitRange();
    void setSnap(bool snap)
    {
        m_snap = snap;
    }
    QString selected() const
    {
        return m_selected;
    }
  signals:
    void frameChanged(int frame);
    void clipSelected(const QString &id);

  protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

  private:
    void requestWave(const QString &path);
    Project *m_project;
    QStringList m_trackRows;
    QHash<QString, QImage> m_waves;
    QSet<QString> m_pendingWaves;
    QGraphicsScene *m_scene;
    QString m_selected;
    int m_frame = 0, m_dragStart = 0, m_originalStart = 0, m_originalDuration = 0, m_trim = 0;
    double m_zoom = 3.0;
    bool m_snap = true, m_dragging = false;
    QGraphicsLineItem *m_playhead = nullptr;
    QGraphicsItem *m_dragItem = nullptr;
};
} // namespace Studio
