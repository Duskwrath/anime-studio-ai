#pragma once
#include <QMainWindow>
#include <QJsonObject>
#include <QTimer>
#include <QElapsedTimer>
#include <QFutureWatcher>
#include "services/pcmrecorder.h"
#include <QMediaPlayer>
#include <QAudioOutput>
#include <QHash>
#include <atomic>
#include <memory>
#include "domain/project.h"
#include "services/jobs.h"
#include "rendering/compositor.h"
class QListWidget;
class QStackedWidget;
class QTableWidget;
class QLabel;
class QPushButton;
class QSlider;
class QVBoxLayout;
class QComboBox;
class QProgressBar;
class QPlainTextEdit;
class QSpinBox;
class QDoubleSpinBox;
class QLineEdit;
class QFrame;
class QCheckBox;
class QGroupBox;
class QTabWidget;
class QTreeWidget;
namespace Studio
{
class Timeline;
class CueStrip;
class MainWindow : public QMainWindow
{
    Q_OBJECT
  public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

  protected:
    void closeEvent(QCloseEvent *event) override;

  private:
    void buildUi();
    void refresh();
    void refreshPage();
    void newProject();
    void openProject();
    void saveProject(bool saveAs = false);
    bool maySwitch();
    void importAssets();
    void importFile(const QString &path, bool link = false, const QJsonObject &provenance = {});
    void addToTimeline(const QString &asset, const QString &rig = {});
    void seek(int frame);
    void renderPreview();
    void syncAudio(bool force = false);
    void togglePlayback();
    void selectClip(const QString &id);
    void writeInspector(bool keyframe = false);
    void startExport();
    void showError(const QString &error);
    void updateJob(const QJsonObject &job);
    QWidget *page(const QString &title, const QString &subtitle, QVBoxLayout **layout);
    QWidget *dashboard();
    QWidget *scenes();
    QWidget *assets();
    QWidget *characters();
    QWidget *script();
    QWidget *generation(bool video);
    QWidget *audio();
    QWidget *lipSync();
    QWidget *queue();
    QWidget *models();
    QWidget *settings();
    QWidget *exportPage();
    QTableWidget *table(QVBoxLayout *layout, const QStringList &headers);
    void fillTable(QTableWidget *table, const QList<QStringList> &rows, const QStringList &ids);
    QString selectedId(QTableWidget *table) const;
    QString chooseAsset(const QString &kind = {}, const QString &title = {});
    QString chooseCharacter();
    void updateAsset(const QJsonObject &asset);
    void startLipAnalysis(const QString &clip);
    void editCue(const QString &clip);
    void editCharacter(const QString &id);
    void refreshModels();
    void refreshRecent();
    void rememberProject(const QString &path);
    void refreshAssetCards();
    void refreshCharacterDetails();
    void refreshGenerationHistory(bool video);
    void refreshLipDetails();
    void renderLipPreview();
    void refreshExportOptions();
    void refreshHardware();
    void exportRig(const QString &id);
    void importRig();
    void openRecent(const QString &path);
    void refreshScenePicker();
    Project m_project;
    JobManager m_jobs;
    QTimer m_autosave, m_playTimer, m_statusTimer;
    QElapsedTimer m_clock;
    int m_frame = 0, m_playFrom = 0;
    QString m_clip, m_recordPath;
    bool m_refreshing = false;
    int m_importing = 0;
    QListWidget *m_navigation = nullptr;
    QStackedWidget *m_stack = nullptr;
    QLabel *m_preview = nullptr, *m_time = nullptr, *m_status = nullptr, *m_projectLabel = nullptr;
    QPushButton *m_play = nullptr;
    Timeline *m_timeline = nullptr;
    QSlider *m_seek = nullptr;
    QTableWidget *m_scenesTable = nullptr, *m_assetsTable = nullptr, *m_charactersTable = nullptr,
                 *m_scriptTable = nullptr, *m_lipTable = nullptr, *m_jobsTable = nullptr,
                 *m_modelsTable = nullptr, *m_audioTable = nullptr;
    QLineEdit *m_search = nullptr;
    QWidget *m_projectBar = nullptr;
    QLabel *m_projectName = nullptr, *m_projectInfo = nullptr, *m_hardwareStatus = nullptr;
    QListWidget *m_recentProjects = nullptr, *m_assetCards = nullptr, *m_scriptScenes = nullptr;
    QLabel *m_assetPreview = nullptr, *m_assetDetails = nullptr, *m_characterPreview = nullptr,
           *m_characterDetails = nullptr;
    QLabel *m_scriptWaveform = nullptr, *m_exportPreview = nullptr, *m_lipPreview = nullptr,
           *m_lipWaveform = nullptr;
    QListWidget *m_lipCharacters = nullptr, *m_lipMouthMap = nullptr, *m_generationHistory[2]{};
    QTreeWidget *m_lipLayers = nullptr;
    QListWidget *m_characterRefs = nullptr;
    QLabel *m_paletteLabel = nullptr;
    QLabel *m_generationPreview[2]{}, *m_generationDetails[2]{};
    QComboBox *m_assetType = nullptr, *m_exportScope = nullptr, *m_exportResolution = nullptr,
              *m_exportFormat = nullptr;
    QLineEdit *m_characterSearch = nullptr, *m_exportDestination = nullptr;
    QSpinBox *m_exportFirst = nullptr, *m_exportCount = nullptr, *m_exportQuality = nullptr;
    QLabel *m_exportEstimate = nullptr, *m_jobDetails = nullptr, *m_modelDetails = nullptr;
    QComboBox *m_jobFilter = nullptr;
    QDoubleSpinBox *m_lipX = nullptr, *m_lipY = nullptr, *m_lipScale = nullptr;
    QCheckBox *m_lipMerge = nullptr, *m_lipHold = nullptr;
    CueStrip *m_cueStrip = nullptr;
    QMediaPlayer *m_mediaPlayer = nullptr;
    QAudioOutput *m_mediaAudio = nullptr;
    QString m_assetSelection;
    QImage m_lastPreview;
    QDoubleSpinBox *m_fadeIn = nullptr, *m_fadeOut = nullptr;
    QGroupBox *m_inspectorAudio = nullptr, *m_inspectorRig = nullptr;
    QLabel *m_inspectorSelected = nullptr, *m_sceneSummary = nullptr, *m_projectSummary = nullptr;
    QComboBox *m_interpolation = nullptr;
    QPlainTextEdit *m_log = nullptr, *m_diagnostics = nullptr;
    QLabel *m_recordState = nullptr;
    QComboBox *m_audioDevice = nullptr;
    QSpinBox *m_start = nullptr, *m_duration = nullptr, *m_source = nullptr;
    QDoubleSpinBox *m_x = nullptr, *m_y = nullptr, *m_scale = nullptr, *m_rotation = nullptr,
                   *m_opacity = nullptr, *m_gain = nullptr;
    PcmRecorder m_recorder;
    QProgressBar *m_audioLevel = nullptr;
    QLabel *m_recordTime = nullptr;
    struct AudioVoice
    {
        QMediaPlayer *player;
        QAudioOutput *output;
        QString asset;
    };
    QHash<QString, AudioVoice> m_voices;
    Compositor m_previewRenderer;
    QFutureWatcher<QImage> m_previewWatcher;
    QFutureWatcher<QImage> m_lipPreviewWatcher;
    Compositor m_lipRenderer;
    bool m_lipPending = false;
    bool m_pendingPreview = false;
    QFutureWatcher<QString> m_exportWatcher;
    std::atomic_bool m_cancelExport{false};
    QProgressBar *m_exportProgress = nullptr;
};
} // namespace Studio
