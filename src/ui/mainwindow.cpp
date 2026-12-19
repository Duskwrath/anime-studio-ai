#include "mainwindow.h"
#include "timeline.h"
#include "widgets/studioicons.h"
#include "widgets/cuestrip.h"
#include "services/tools.h"
#include <QtWidgets>
#include <QtConcurrent>
#include <QMediaDevices>
#include <QStandardPaths>
#include <QSettings>
#include <QDir>
#include <QFileInfo>
#include <QSignalBlocker>
#include <QJsonDocument>
#include <QStorageInfo>
#include <QCloseEvent>
namespace Studio
{
MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent), m_project(this), m_jobs(this)
{
    setWindowTitle(tr("Anime Studio AI — Qt 6 (Linux)"));
    setWindowIcon(studioIcon("brand", QColor("#a98af1")));
    resize(1440, 900);
    setMinimumSize(1000, 650);
    m_mediaPlayer = new QMediaPlayer(this);
    m_mediaAudio = new QAudioOutput(this);
    m_mediaPlayer->setAudioOutput(m_mediaAudio);
    {
        QSettings settings;
        auto jobs = QJsonDocument::fromJson(settings.value("global/jobs").toByteArray()).array();
        for (int i = 0; i < jobs.size(); ++i)
        {
            auto job = jobs[i].toObject();
            if (QStringList{"Running", "Queued", "Verifying"}.contains(job.value("state").toString()))
            {
                job["state"] = "Interrupted";
                jobs[i] = job;
            }
        }
        settings.setValue("global/jobs", QJsonDocument(jobs).toJson());
    }
    buildUi();
    connect(&m_project, &Project::changed, this, &MainWindow::refresh);
    connect(&m_project, &Project::editRejected, this,
            [this](const QString &reason) { statusBar()->showMessage(reason, 5000); });
    connect(&m_project, &Project::sceneChanged, this,
            [this]
            {
                seek(0);
                refresh();
            });
    connect(&m_project, &Project::saved, this, &MainWindow::refresh);
    connect(&m_jobs, &JobManager::updated, this, &MainWindow::updateJob);
    connect(&m_jobs, &JobManager::log, this,
            [this](const QString &s) { m_log->appendPlainText(s.trimmed()); });
    m_autosave.setInterval(QSettings().value("general/autosave_seconds", 30).toInt() * 1000);
    connect(&m_autosave, &QTimer::timeout, this,
            [this]
            {
                if (m_project.isOpen() && m_project.isDirty())
                {
                    QString error;
                    if (!m_project.save(&error, true))
                        m_status->setText(error);
                }
            });
    m_autosave.start();
    m_statusTimer.setInterval(5000);
    connect(&m_statusTimer, &QTimer::timeout, this,
            [this]
            {
                QFile f("/proc/meminfo");
                QString memory;
                if (f.open(QIODevice::ReadOnly))
                {
                    for (const auto &line : QString::fromUtf8(f.readAll()).split('\n'))
                        if (line.startsWith("MemAvailable:"))
                            memory = line.trimmed();
                }
                m_status->setText(tr("%1  •  %2  •  %3  •  Local workspace")
                                      .arg(m_project.isOpen() ? (!m_project.isDirty() ? "Saved" : "Modified")
                                                              : "No project",
                                           memory, m_jobs.busy() ? "Job running" : "Queue idle"));
            });
    m_statusTimer.start();
    m_playTimer.setInterval(16);
    connect(&m_playTimer, &QTimer::timeout, this,
            [this]
            {
                const int frame = m_playFrom + int(m_clock.elapsed() * m_project.fps() / 1000);
                if (frame >= m_project.duration())
                {
                    togglePlayback();
                    seek(m_project.duration() - 1);
                }
                else
                    seek(frame);
            });
    connect(&m_previewWatcher, &QFutureWatcher<QImage>::finished, this,
            [this]
            {
                const auto image = m_previewWatcher.result();
                if (!image.isNull())
                {
                    m_lastPreview = image;
                    for (auto *label : {m_preview, m_exportPreview})
                        if (label && label->isVisible())
                            label->setPixmap(QPixmap::fromImage(image).scaled(
                                label->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
                }
                if (m_pendingPreview)
                {
                    m_pendingPreview = false;
                    renderPreview();
                }
            });
    connect(&m_lipPreviewWatcher, &QFutureWatcher<QImage>::finished, this,
            [this]
            {
                auto image = m_lipPreviewWatcher.result();
                if (!image.isNull() && m_navigation->currentRow() == 8)
                    m_lipPreview->setPixmap(QPixmap::fromImage(image).scaled(
                        m_lipPreview->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
                if (m_lipPending)
                {
                    m_lipPending = false;
                    renderLipPreview();
                }
            });
    connect(&m_exportWatcher, &QFutureWatcher<QString>::finished, this,
            [this]
            {
                const auto result = m_exportWatcher.result();
                if (!result.isEmpty())
                    showError(result);
                else
                    statusBar()->showMessage(tr("Export complete and verified."), 10000);
            });
    connect(&m_recorder, &PcmRecorder::failed, this, &MainWindow::showError);
    connect(&m_recorder, &PcmRecorder::stateChanged, m_recordState, &QLabel::setText);
    connect(&m_recorder, &PcmRecorder::levelChanged, m_audioLevel, &QProgressBar::setValue);
    connect(&m_recorder, &PcmRecorder::durationChanged, this,
            [this](qint64 ms)
            {
                m_recordTime->setText(QString("%1:%2.%3")
                                          .arg(ms / 60000, 2, 10, QChar('0'))
                                          .arg(ms / 1000 % 60, 2, 10, QChar('0'))
                                          .arg(ms / 100 % 10));
            });
    connect(&m_recorder, &PcmRecorder::completed, this, [this](const QString &path) { importFile(path); });
    refresh();
}
MainWindow::~MainWindow()
{
    m_cancelExport = true;
    m_exportWatcher.waitForFinished();
    m_previewWatcher.waitForFinished();
    m_lipPreviewWatcher.waitForFinished();
}
void MainWindow::buildUi()
{
    auto *file = menuBar()->addMenu(tr("&File"));
    file->addAction(tr("New Project"), QKeySequence::New, this, &MainWindow::newProject);
    file->addAction(tr("Open Project"), QKeySequence::Open, this, &MainWindow::openProject);
    file->addAction(tr("Save"), QKeySequence::Save, this, [this] { saveProject(); });
    file->addAction(tr("Save As"), QKeySequence::SaveAs, this, [this] { saveProject(true); });
    file->addSeparator();
    file->addAction(tr("Import Assets"), QKeySequence("Ctrl+I"), this, &MainWindow::importAssets);
    file->addAction(tr("Export"), QKeySequence("Ctrl+E"), this, &MainWindow::startExport);
    auto *edit = menuBar()->addMenu(tr("&Edit"));
    auto *undo = m_project.undo()->createUndoAction(this, tr("Undo"));
    undo->setShortcut(QKeySequence::Undo);
    edit->addAction(undo);
    auto *redo = m_project.undo()->createRedoAction(this, tr("Redo"));
    redo->setShortcut(QKeySequence::Redo);
    edit->addAction(redo);
    auto *view = menuBar()->addMenu(tr("&View"));
    view->addAction(tr("Studio"), this, [this] { m_navigation->setCurrentRow(0); });
    view->addAction(tr("Full screen"), QKeySequence("F11"), this,
                    [this] { isFullScreen() ? showNormal() : showFullScreen(); });
    auto *projectMenu = menuBar()->addMenu(tr("&Project"));
    projectMenu->addAction(tr("Projects"), this, [this] { m_navigation->setCurrentRow(0); });
    projectMenu->addAction(tr("Scenes"), this, [this] { m_navigation->setCurrentRow(1); });
    projectMenu->addAction(tr("Characters"), this, [this] { m_navigation->setCurrentRow(2); });
    projectMenu->addAction(tr("Assets"), this, [this] { m_navigation->setCurrentRow(3); });
    auto *generateMenu = menuBar()->addMenu(tr("&Generate"));
    generateMenu->addAction(tr("Image AI"), this, [this] { m_navigation->setCurrentRow(5); });
    generateMenu->addAction(tr("Video AI"), this, [this] { m_navigation->setCurrentRow(6); });
    generateMenu->addAction(tr("Model Manager"), this, [this] { m_navigation->setCurrentRow(10); });
    auto *timelineMenu = menuBar()->addMenu(tr("&Timeline"));
    timelineMenu->addAction(tr("Play / Pause"), this, &MainWindow::togglePlayback);
    timelineMenu->addAction(tr("Split selected clip"), this,
                            [this] { m_project.splitClip(m_clip, m_frame); });
    timelineMenu->addAction(tr("Remove selected clip"), this, [this] { m_project.removeClip(m_clip); });
    auto *help = menuBar()->addMenu(tr("&Help"));
    help->addAction(tr("Hardware and settings"), this, [this] { m_navigation->setCurrentRow(12); });
    help->addAction(tr("About Anime Studio AI"), this,
                    [this]
                    {
                        QMessageBox::about(this, tr("Anime Studio AI"),
                                           tr("Native Qt 6 desktop anime production studio."));
                    });
    auto *shell = new QWidget;
    shell->setObjectName("shell");
    auto *outer = new QHBoxLayout(shell);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    auto *side = new QWidget;
    side->setObjectName("sidebar");
    side->setFixedWidth(160);
    auto *sideLayout = new QVBoxLayout(side);
    sideLayout->setContentsMargins(6, 8, 6, 8);
    auto *brand = new QHBoxLayout;
    brand->setContentsMargins(6, 3, 0, 8);
    brand->setSpacing(7);
    auto *brandIcon = new QLabel;
    brandIcon->setPixmap(studioIcon("brand", QColor("#b397fa")).pixmap(27, 27));
    brand->addWidget(brandIcon);
    m_projectLabel = new QLabel(tr("Anime Studio AI"));
    m_projectLabel->setObjectName("projectLabel");
    m_projectLabel->setWordWrap(false);
    brand->addWidget(m_projectLabel, 1);
    sideLayout->addLayout(brand);
    m_navigation = new QListWidget;
    m_navigation->setObjectName("navigation");
    sideLayout->addWidget(m_navigation, 1);
    outer->addWidget(side);
    auto *content = new QWidget;
    auto *contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(0);
    outer->addWidget(content, 1);
    m_projectBar = new QWidget;
    m_projectBar->setObjectName("projectBar");
    auto *bar = new QHBoxLayout(m_projectBar);
    bar->setContentsMargins(14, 6, 14, 6);
    m_projectName = new QLabel(tr("No project"));
    m_projectName->setObjectName("chip");
    bar->addWidget(m_projectName);
    bar->addStretch();
    m_projectInfo = new QLabel;
    m_projectInfo->setObjectName("chip");
    bar->addWidget(m_projectInfo);
    contentLayout->addWidget(m_projectBar);
    m_projectBar->hide();
    m_stack = new QStackedWidget;
    contentLayout->addWidget(m_stack, 1);
    auto *sceneShell = new QWidget;
    sceneShell->setObjectName("studioPage");
    auto *sceneLayout = new QVBoxLayout(sceneShell);
    sceneLayout->setContentsMargins(8, 8, 8, 8);
    sceneLayout->setSpacing(0);
    auto *mainSplit = new QSplitter(Qt::Vertical);
    sceneLayout->addWidget(mainSplit, 1);
    auto *top = new QSplitter(Qt::Horizontal);
    mainSplit->addWidget(top);
    auto *sceneList = scenes();
    sceneList->setMinimumWidth(235);
    sceneList->setMaximumWidth(400);
    top->addWidget(sceneList);
    const QList<QPair<QString, QWidget *>> pages = {
        {tr("Projects"), dashboard()},      {tr("Scenes"), sceneShell},
        {tr("Characters"), characters()},   {tr("Assets"), assets()},
        {tr("Script"), script()},           {tr("Image AI"), generation(false)},
        {tr("Video AI"), generation(true)}, {tr("Audio"), audio()},
        {tr("Lip Sync"), lipSync()},        {tr("Queue"), queue()},
        {tr("Models"), models()},           {tr("Export"), exportPage()},
        {tr("Settings"), settings()}};
    const QStringList icons{"folder", "scenes", "user",  "image",  "script", "imageai", "video",
                            "audio",  "mouth",  "queue", "models", "export", "settings"};
    m_navigation->setIconSize(QSize(21, 21));
    for (int index = 0; index < pages.size(); ++index)
    {
        auto *item = new QListWidgetItem(studioIcon(icons[index]), pages[index].first, m_navigation);
        item->setSizeHint(QSize(140, 43));
        m_stack->addWidget(pages[index].second);
    }
    connect(m_navigation, &QListWidget::currentRowChanged, this,
            [this](int i)
            {
                if (i < 0)
                    return;
                if (m_playTimer.isActive())
                    togglePlayback();
                m_mediaPlayer->stop();
                m_stack->setCurrentIndex(i);
                m_projectBar->setVisible(m_project.isOpen() && i != 0 && i != 12);
                refreshPage();
                if (i == 1 && m_timeline)
                    m_timeline->fitRange();
                if (i == 1 || i == 11)
                    renderPreview();
            });
    m_navigation->setCurrentRow(0);
    auto *workspace = new QWidget;
    workspace->setObjectName("panel");
    auto *wl = new QVBoxLayout(workspace);
    wl->setContentsMargins(12, 10, 12, 10);
    auto *heading = new QLabel(tr("Scene preview"));
    heading->setObjectName("sectionTitle");
    wl->addWidget(heading);
    m_preview = new QLabel(tr("Create a project to begin"));
    m_preview->setAlignment(Qt::AlignCenter);
    m_preview->setMinimumSize(260, 150);
    m_preview->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    m_preview->setObjectName("preview");
    wl->addWidget(m_preview, 1);
    auto *transport = new QHBoxLayout;
    m_play = new QPushButton(tr("Play"));
    m_play->setIcon(studioIcon("play", QColor("#b79af7")));
    connect(m_play, &QPushButton::clicked, this, &MainWindow::togglePlayback);
    transport->addWidget(m_play);
    auto *back = new QPushButton("◀");
    connect(back, &QPushButton::clicked, this, [this] { seek(m_frame - 1); });
    transport->addWidget(back);
    auto *next = new QPushButton("▶");
    connect(next, &QPushButton::clicked, this, [this] { seek(m_frame + 1); });
    transport->addWidget(next);
    m_seek = new QSlider(Qt::Horizontal);
    connect(m_seek, &QSlider::sliderMoved, this, &MainWindow::seek);
    transport->addWidget(m_seek, 1);
    m_time = new QLabel("00:00:00:00");
    transport->addWidget(m_time);
    wl->addLayout(transport);
    top->addWidget(workspace);
    auto *inspectorTabs = new QTabWidget;
    inspectorTabs->setMinimumWidth(280);
    inspectorTabs->setMaximumWidth(410);
    auto *inspector = new QWidget;
    inspector->setObjectName("panel");
    auto *il = new QVBoxLayout(inspector);
    il->setContentsMargins(9, 8, 9, 8);
    il->setSpacing(7);
    m_inspectorSelected = new QLabel(tr("Select a clip"));
    m_inspectorSelected->setObjectName("sectionTitle");
    m_inspectorSelected->setWordWrap(true);
    il->addWidget(m_inspectorSelected);
    QFormLayout *form = nullptr;
    auto group = [&](const QString &name)
    {
        auto *box = new QGroupBox(name);
        form = new QFormLayout(box);
        form->setContentsMargins(8, 10, 8, 6);
        form->setSpacing(5);
        il->addWidget(box);
        return box;
    };
    auto integer = [&](const QString &n)
    {
        auto *s = new QSpinBox;
        s->setRange(0, 1000000);
        form->addRow(n, s);
        return s;
    };
    auto decimal = [&](const QString &n, double min, double max)
    {
        auto *s = new QDoubleSpinBox;
        s->setRange(min, max);
        s->setDecimals(2);
        s->setSingleStep(0.1);
        form->addRow(n, s);
        return s;
    };
    group(tr("Transform"));
    m_x = decimal("X", -10000, 10000);
    m_y = decimal("Y", -10000, 10000);
    m_scale = decimal(tr("Scale"), 0.01, 10);
    m_rotation = decimal(tr("Rotation"), -360, 360);
    m_opacity = decimal(tr("Opacity"), 0, 1);
    group(tr("Clip Range"));
    m_start = integer(tr("Start frame"));
    m_duration = integer(tr("Length"));
    m_source = integer(tr("Source in"));
    m_inspectorRig = group(tr("Character / Mouth"));
    auto *lip = new QPushButton(tr("Open Lip Sync"));
    lip->setIcon(studioIcon("mouth"));
    form->addRow(lip);
    connect(lip, &QPushButton::clicked, this, [this] { m_navigation->setCurrentRow(8); });
    m_inspectorRig->hide();
    m_inspectorAudio = group(tr("Audio"));
    m_gain = decimal(tr("Gain"), 0, 4);
    m_fadeIn = decimal(tr("Fade in (s)"), 0, 120);
    m_fadeOut = decimal(tr("Fade out (s)"), 0, 120);
    m_inspectorAudio->hide();
    group(tr("Animation"));
    m_interpolation = new QComboBox;
    m_interpolation->addItems({tr("Linear"), tr("Hold")});
    form->addRow(tr("Interpolation"), m_interpolation);
    auto *key = new QPushButton(tr("Set keyframe"));
    connect(key, &QPushButton::clicked, this, [this] { writeInspector(true); });
    form->addRow(key);
    auto *apply = new QPushButton(tr("Apply values"));
    apply->setObjectName("primary");
    connect(apply, &QPushButton::clicked, this, [this] { writeInspector(); });
    il->addWidget(apply);
    il->addStretch();
    auto *scroll = new QScrollArea;
    scroll->setWidget(inspector);
    scroll->setWidgetResizable(true);
    inspectorTabs->addTab(scroll, tr("Inspector"));
    auto *scenePage = new QWidget;
    auto *sceneInfo = new QVBoxLayout(scenePage);
    m_sceneSummary = new QLabel(tr("No scene"));
    m_sceneSummary->setWordWrap(true);
    sceneInfo->addWidget(m_sceneSummary);
    auto *duration = new QPushButton(tr("Edit scene duration"));
    sceneInfo->addWidget(duration);
    connect(duration, &QPushButton::clicked, this,
            [this]
            {
                auto scene = m_project.scene();
                if (scene.isEmpty())
                    return;
                bool ok = false;
                auto seconds = QInputDialog::getDouble(
                    this, tr("Scene duration"), tr("Seconds"),
                    double(scene.value("duration_frames").toInt()) / m_project.fps(), 0.04, 3600, 3, &ok);
                if (ok)
                {
                    scene["duration_frames"] = qMax(1, qRound(seconds * m_project.fps()));
                    m_project.setItems("scenes", replace(m_project.items("scenes"), scene),
                                       tr("Scene duration"));
                }
            });
    sceneInfo->addStretch();
    inspectorTabs->addTab(scenePage, tr("Scene"));
    auto *projectPage = new QWidget;
    auto *projectInfo = new QVBoxLayout(projectPage);
    m_projectSummary = new QLabel(tr("No project"));
    m_projectSummary->setWordWrap(true);
    projectInfo->addWidget(m_projectSummary);
    auto *save = new QPushButton(tr("Save Project"));
    projectInfo->addWidget(save);
    connect(save, &QPushButton::clicked, this, [this] { saveProject(); });
    projectInfo->addStretch();
    inspectorTabs->addTab(projectPage, tr("Project"));
    top->addWidget(inspectorTabs);
    top->setSizes({250, 800, 315});
    auto *timelineArea = new QWidget;
    timelineArea->setObjectName("panel");
    auto *tl = new QVBoxLayout(timelineArea);
    tl->setContentsMargins(8, 8, 8, 4);
    auto *tools = new QHBoxLayout;
    auto *title = new QLabel(tr("Timeline"));
    title->setObjectName("sectionTitle");
    tools->addWidget(title);
    auto add = [&](QString s, auto fn)
    {
        auto *b = new QPushButton(s);
        b->setIcon(actionIcon(s));
        connect(b, &QPushButton::clicked, this, fn);
        tools->addWidget(b);
    };
    add(tr("Add track"),
        [this]
        {
            if (!m_project.isOpen())
                return;
            bool ok = false;
            const auto name =
                QInputDialog::getText(this, tr("Track"), tr("Name"), QLineEdit::Normal, {}, &ok);
            if (!ok || name.isEmpty())
                return;
            const auto type = QInputDialog::getItem(this, tr("Track"), tr("Type"),
                                                    {"visual", "character", "dialogue", "audio", "subtitle"},
                                                    0, false, &ok);
            if (ok)
            {
                const auto rig = type == "dialogue" ? chooseCharacter() : QString{};
                if (type == "dialogue" && rig.isEmpty())
                    return;
                m_project.addTrack(name, type, rig);
                if (type == "subtitle")
                {
                    m_project.addClip(m_project.items("tracks").last().toObject().value("id").toString(), {},
                                      m_frame, m_project.fps() * 3);
                    auto c = m_project.items("clips").last().toObject();
                    c["text"] = QInputDialog::getMultiLineText(this, tr("Subtitle"), tr("Text"));
                    m_project.updateClip(c, tr("Subtitle text"));
                }
            }
        });
    add(tr("Track options"),
        [this]
        {
            QStringList names, ids;
            for (const auto &v : m_project.items("tracks"))
            {
                auto t = v.toObject();
                if (t.value("scene_id").toString() != m_project.sceneId())
                    continue;
                names << t.value("name").toString();
                ids << t.value("id").toString();
            }
            bool ok = false;
            auto name = QInputDialog::getItem(this, tr("Track"), tr("Select"), names, 0, false, &ok);
            if (!ok)
                return;
            auto t = findItem(m_project.items("tracks"), ids.value(names.indexOf(name)));
            QDialog d(this);
            QVBoxLayout l(&d);
            QHash<QString, QCheckBox *> checks;
            for (auto key : {"visible", "muted", "locked", "solo"})
            {
                auto *c = new QCheckBox(key);
                c->setChecked(t.value(key).toBool(QString(key) == "visible"));
                l.addWidget(c);
                checks[key] = c;
            }
            QDialogButtonBox buttons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
            l.addWidget(&buttons);
            connect(&buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
            connect(&buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
            if (d.exec() == QDialog::Accepted)
            {
                for (auto i = checks.begin(); i != checks.end(); ++i)
                    t[i.key()] = i.value()->isChecked();
                m_project.setItems("tracks", replace(m_project.items("tracks"), t), tr("Track options"));
            }
        });
    add(tr("Split"), [this] { m_project.splitClip(m_clip, m_frame); });
    add(tr("Remove"), [this] { m_project.removeClip(m_clip); });
    auto *snap = new QCheckBox(tr("Snap"));
    snap->setChecked(true);
    tools->addWidget(snap);
    tools->addStretch();
    add(tr("Fit"), [this] { m_timeline->fitRange(); });
    auto *zoom = new QSlider(Qt::Horizontal);
    zoom->setRange(1, 15);
    zoom->setValue(3);
    zoom->setFixedWidth(110);
    tools->addWidget(new QLabel(tr("Zoom")));
    tools->addWidget(zoom);
    tl->addLayout(tools);
    m_timeline = new Timeline(&m_project);
    tl->addWidget(m_timeline, 1);
    connect(snap, &QCheckBox::toggled, m_timeline, &Timeline::setSnap);
    connect(zoom, &QSlider::valueChanged, m_timeline, [this](int v) { m_timeline->setZoom(v); });
    connect(m_timeline, &Timeline::frameChanged, this, &MainWindow::seek);
    connect(m_timeline, &Timeline::clipSelected, this, &MainWindow::selectClip);
    mainSplit->addWidget(timelineArea);
    timelineArea->setMinimumHeight(315);
    mainSplit->setSizes({500, 355});
    auto *space = new QShortcut(QKeySequence(Qt::Key_Space), m_timeline);
    space->setContext(Qt::WidgetWithChildrenShortcut);
    connect(space, &QShortcut::activated, this, &MainWindow::togglePlayback);
    setCentralWidget(shell);
    m_status = new QLabel(tr("●  Local workspace   |   Ready"));
    statusBar()->addWidget(m_status, 1);
}
void MainWindow::showError(const QString &error)
{
    if (!error.isEmpty())
        QMessageBox::warning(this, tr("Anime Studio AI"), error);
}
bool MainWindow::maySwitch()
{
    if (m_jobs.busy() || m_exportWatcher.isRunning() || m_importing || m_recorder.active())
    {
        showError(tr("Finish or cancel active work first."));
        return false;
    }
    if (!m_project.isOpen() || !m_project.isDirty())
        return true;
    auto choice = QMessageBox::question(this, tr("Unsaved project"), tr("Save changes before leaving?"),
                                        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (choice == QMessageBox::Cancel)
        return false;
    if (choice == QMessageBox::Save)
    {
        QString error;
        if (!m_project.save(&error))
        {
            showError(error);
            return false;
        }
    }
    return true;
}
void MainWindow::newProject()
{
    if (!maySwitch())
        return;
    QDialog d(this);
    d.setWindowTitle(tr("New Project"));
    d.resize(620, 420);
    QVBoxLayout layout(&d);
    layout.setContentsMargins(20, 16, 20, 16);
    auto *titleLabel = new QLabel(tr("New Project"));
    titleLabel->setObjectName("pageTitle");
    layout.addWidget(titleLabel);
    auto *subtitle = new QLabel(tr("Create a new anime project."));
    subtitle->setObjectName("subtitle");
    layout.addWidget(subtitle);
    auto *nameRow = new QHBoxLayout;
    layout.addLayout(nameRow);
    auto *logo = new QLabel;
    logo->setPixmap(studioIcon("brand", QColor("#ac8cf5")).pixmap(70, 70));
    nameRow->addWidget(logo);
    auto *form = new QFormLayout;
    nameRow->addLayout(form, 1);
    QLineEdit title("Untitled Anime"), folder(QDir::home().filePath("AnimeProjects/Untitled Anime"));
    form->addRow(tr("Project Name *"), &title);
    auto *path = new QWidget;
    auto *pathRow = new QHBoxLayout(path);
    pathRow->setContentsMargins(0, 0, 0, 0);
    pathRow->addWidget(&folder, 1);
    auto *choose = new QPushButton;
    choose->setIcon(studioIcon("folder"));
    pathRow->addWidget(choose);
    form->addRow(tr("Project Folder *"), path);
    connect(choose, &QPushButton::clicked, &d,
            [&]
            {
                auto p = QFileDialog::getExistingDirectory(&d, tr("Project folder"));
                if (!p.isEmpty())
                    folder.setText(p);
            });
    connect(&title, &QLineEdit::textEdited, &d,
            [&](const QString &text) { folder.setText(QDir::home().filePath("AnimeProjects/" + text)); });
    QComboBox aspect;
    aspect.addItems({"16:9 (Widescreen)", "16:9 (Full HD)", "16:9 (Preview)", "9:16 (Portrait)",
                     "1:1 (Square)", "Custom"});
    QSpinBox width, height, fps, seconds;
    width.setRange(64, 8192);
    height.setRange(64, 8192);
    width.setValue(1280);
    height.setValue(720);
    fps.setRange(1, 120);
    fps.setValue(24);
    seconds.setRange(1, 3600);
    seconds.setValue(15);
    QComboBox sampleRate;
    sampleRate.addItem("48 kHz (PCM)");
    auto *grid = new QGridLayout;
    layout.addLayout(grid);
    grid->addWidget(new QLabel(tr("Resolution / Aspect Ratio")), 0, 0);
    grid->addWidget(new QLabel(tr("Width")), 0, 1);
    grid->addWidget(new QLabel(tr("Height")), 0, 2);
    grid->addWidget(&aspect, 1, 0);
    grid->addWidget(&width, 1, 1);
    grid->addWidget(&height, 1, 2);
    grid->addWidget(new QLabel(tr("Frame Rate (FPS)")), 2, 0);
    grid->addWidget(new QLabel(tr("Audio Sample Rate")), 2, 1, 1, 2);
    grid->addWidget(&fps, 3, 0);
    grid->addWidget(&sampleRate, 3, 1, 1, 2);
    grid->addWidget(new QLabel(tr("Initial duration (seconds)")), 4, 0);
    grid->addWidget(&seconds, 4, 1);
    connect(&aspect, &QComboBox::currentIndexChanged, &d,
            [&](int i)
            {
                const QList<QSize> sizes{{1280, 720}, {1920, 1080}, {854, 480}, {1080, 1920}, {1024, 1024}};
                if (i < sizes.size())
                {
                    width.setValue(sizes[i].width());
                    height.setValue(sizes[i].height());
                }
            });
    layout.addStretch();
    QDialogButtonBox buttons(QDialogButtonBox::Cancel | QDialogButtonBox::Ok);
    auto *create = buttons.button(QDialogButtonBox::Ok);
    create->setText(tr("Create Project"));
    create->setObjectName("primary");
    layout.addWidget(&buttons);
    connect(&buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    connect(&buttons, &QDialogButtonBox::accepted, &d,
            [&]
            {
                if (title.text().trimmed().isEmpty() || folder.text().trimmed().isEmpty() ||
                    width.value() % 2 || height.value() % 2)
                {
                    QMessageBox::warning(&d, tr("Project settings"),
                                         tr("Enter a name, folder and even canvas dimensions."));
                    return;
                }
                d.accept();
            });
    if (d.exec() != QDialog::Accepted)
        return;
    QString error;
    if (!m_project.create(folder.text(), title.text(), {width.value(), height.value()}, fps.value(),
                          seconds.value(), &error))
        showError(error);
    else
    {
        rememberProject(QDir(m_project.directory()).filePath("project.json"));
        seek(0);
        m_navigation->setCurrentRow(1);
    }
}
void MainWindow::openProject()
{
    if (!maySwitch())
        return;
    const auto path = QFileDialog::getOpenFileName(this, tr("Open project or recovery manifest"),
                                                   QSettings().value("recent", QDir::homePath()).toString(),
                                                   tr("Project JSON (*.json)"));
    if (path.isEmpty())
        return;
    QString error;
    if (!m_project.open(path, &error))
        showError(error);
    else
    {
        rememberProject(path);
        seek(0);
    }
}
void MainWindow::saveProject(bool saveAs)
{
    if (!m_project.isOpen())
        return;
    QString error;
    if (saveAs)
    {
        const auto directory =
            QFileDialog::getExistingDirectory(this, tr("Duplicate project into new folder"));
        if (directory.isEmpty())
            return;
        if (!m_project.saveAs(directory, &error))
            showError(error);
        else
            rememberProject(QDir(m_project.directory()).filePath("project.json"));
    }
    else if (!m_project.save(&error))
        showError(error);
}
void MainWindow::closeEvent(QCloseEvent *event)
{
    if (maySwitch())
        event->accept();
    else
        event->ignore();
}
void MainWindow::importAssets()
{
    if (!m_project.isOpen())
    {
        showError(tr("Create or open a project first."));
        return;
    }
    const auto files = QFileDialog::getOpenFileNames(this, tr("Import media"), {},
                                                     tr("Media (*.png *.jpg *.jpeg *.webp *.mp4 *.webm *.mov "
                                                        "*.mkv *.wav *.flac *.mp3 *.m4a *.ogg *.aac)"));
    for (const auto &file : files)
        importFile(file);
}
void MainWindow::importFile(const QString &path, bool link, const QJsonObject &provenance)
{
    if (!m_project.isOpen())
        return;
    auto *watcher = new QFutureWatcher<QPair<QJsonObject, QString>>(this);
    const auto directory = m_project.directory();
    ++m_importing;
    connect(watcher, &QFutureWatcher<QPair<QJsonObject, QString>>::finished, this,
            [this, watcher, directory]
            {
                const auto result = watcher->result();
                watcher->deleteLater();
                --m_importing;
                if (!result.second.isEmpty())
                {
                    showError(result.second);
                    return;
                }
                if (directory == m_project.directory())
                    updateAsset(result.first);
            });
    watcher->setFuture(QtConcurrent::run(
        [directory, path, link, provenance]
        {
            QString error;
            auto asset = importMedia(directory, path, link, provenance, &error);
            return qMakePair(asset, error);
        }));
}
void MainWindow::updateAsset(const QJsonObject &asset)
{
    m_project.setItems("assets", replace(m_project.items("assets"), asset), tr("Import asset"));
}
void MainWindow::addToTimeline(const QString &asset, const QString &rig)
{
    if (!m_project.isOpen())
        return;
    const auto a = findItem(m_project.items("assets"), asset);
    if (a.isEmpty() && rig.isEmpty())
        return;
    QStringList names, ids;
    for (const auto &v : m_project.items("tracks"))
    {
        const auto t = v.toObject();
        const auto kind = t.value("kind").toString();
        if (t.value("scene_id").toString() != m_project.sceneId() || t.value("locked").toBool())
            continue;
        if (!rig.isEmpty()               ? kind != "character"
            : a.value("kind") == "audio" ? (kind != "audio" && kind != "dialogue")
                                         : (kind != "visual" && kind != "character"))
            continue;
        names << t.value("name").toString();
        ids << t.value("id").toString();
    }
    if (names.isEmpty())
    {
        showError(tr("Add a compatible track first."));
        return;
    }
    bool ok = false;
    const auto name = QInputDialog::getItem(this, tr("Add to timeline"), tr("Track"), names, 0, false, &ok);
    if (!ok)
        return;
    const int length = a.value("duration").toDouble() > 0
                           ? qMax(1, qRound(a.value("duration").toDouble() * m_project.fps()))
                           : qMax(1, m_project.duration() - m_frame);
    m_project.addClip(ids[names.indexOf(name)], asset, m_frame, length, rig);
}
void MainWindow::refresh()
{
    if (!m_project.isOpen())
    {
        refreshRecent();
        refreshPage();
        return;
    }
    m_projectName->setText(tr("Project: %1").arg(m_project.data().value("title").toString()));
    m_projectInfo->setText(QString("%1 × %2   |   %3 FPS   |   %4 scenes")
                               .arg(m_project.size().width())
                               .arg(m_project.size().height())
                               .arg(m_project.fps())
                               .arg(m_project.items("scenes").size()));
    m_projectBar->setVisible(m_navigation->currentRow() != 0 && m_navigation->currentRow() != 12);
    setWindowTitle(tr("Anime Studio AI — %1").arg(m_project.data().value("title").toString()));
    if (m_sceneSummary)
        m_sceneSummary->setText(QString("<h3>%1</h3><p>Duration: %2 frames</p><p>%3</p>")
                                    .arg(m_project.scene().value("name").toString().toHtmlEscaped())
                                    .arg(m_project.duration())
                                    .arg(m_project.scene().value("description").toString().toHtmlEscaped()));
    if (m_projectSummary)
        m_projectSummary->setText(QString("<h3>%1</h3><p>%2 × %3 · %4 FPS</p><p>%5</p>")
                                      .arg(m_project.data().value("title").toString().toHtmlEscaped())
                                      .arg(m_project.size().width())
                                      .arg(m_project.size().height())
                                      .arg(m_project.fps())
                                      .arg(m_project.directory().toHtmlEscaped()));
    m_seek->setRange(0, qMax(0, m_project.duration() - 1));
    m_frame = qMin(m_frame, m_project.duration() - 1);
    refreshPage();
    selectClip(m_clip);
    renderPreview();
}
void MainWindow::seek(int frame)
{
    if (!m_project.isOpen())
        return;
    frame = qBound(0, frame, qMax(0, m_project.duration() - 1));
    const bool changed = frame != m_frame;
    m_frame = frame;
    m_timeline->setFrame(frame);
    if (m_cueStrip)
        m_cueStrip->setFrame(frame);
    if (m_navigation->currentRow() == 8 && changed)
        renderLipPreview();
    m_seek->setValue(frame);
    const int f = m_project.fps(), secs = frame / f;
    m_time->setText(QString("%1:%2:%3:%4")
                        .arg(secs / 3600, 2, 10, QChar('0'))
                        .arg((secs / 60) % 60, 2, 10, QChar('0'))
                        .arg(secs % 60, 2, 10, QChar('0'))
                        .arg(frame % f, 2, 10, QChar('0')));
    if (changed)
        renderPreview();
    syncAudio(!m_playTimer.isActive());
}
void MainWindow::renderPreview()
{
    if (!m_project.isOpen())
        return;
    if (m_previewWatcher.isRunning())
    {
        m_pendingPreview = true;
        return;
    }
    const auto data = m_project.data();
    const auto directory = m_project.directory(), scene = m_project.sceneId();
    const int frame = m_frame;
    const QSize size = m_project.size().scaled({640, 360}, Qt::KeepAspectRatio);
    m_previewWatcher.setFuture(
        QtConcurrent::run([this, data, directory, scene, frame, size]
                          { return m_previewRenderer.frame(data, directory, scene, frame, size); }));
}
void MainWindow::togglePlayback()
{
    if (!m_project.isOpen())
        return;
    if (m_playTimer.isActive())
    {
        m_playTimer.stop();
        m_play->setText(tr("Play"));
        syncAudio();
    }
    else
    {
        m_playFrom = m_frame;
        m_clock.restart();
        m_playTimer.start();
        m_play->setText(tr("Pause"));
        syncAudio(true);
    }
}
void MainWindow::syncAudio(bool force)
{
    const auto tracks = m_project.items("tracks");
    QSet<QString> active;
    for (const auto &v : m_project.items("clips"))
    {
        auto c = v.toObject();
        auto t = findItem(tracks, c.value("track_id").toString());
        const auto kind = t.value("kind").toString();
        const int start = c.value("start_frame").toInt();
        const auto id = c.value("id").toString();
        if (c.value("scene_id").toString() != m_project.sceneId() ||
            (kind != "audio" && kind != "dialogue") || t.value("muted").toBool() ||
            !t.value("visible").toBool(true) || m_frame < start ||
            m_frame >= start + c.value("duration_frames").toInt())
            continue;
        bool solo = false;
        for (const auto &tv : tracks)
        {
            auto track = tv.toObject();
            if (track.value("scene_id").toString() == m_project.sceneId() && track.value("kind") == kind &&
                track.value("solo").toBool())
                solo = true;
        }
        if (solo && !t.value("solo").toBool())
            continue;
        const auto path = m_project.assetPath(c.value("asset_id").toString());
        if (!QFileInfo::exists(path))
            continue;
        active.insert(id);
        if (!m_voices.contains(id))
        {
            auto *player = new QMediaPlayer(this);
            auto *out = new QAudioOutput(this);
            player->setAudioOutput(out);
            m_voices.insert(id, {player, out, {}});
        }
        auto &voice = m_voices[id];
        if (voice.asset != path)
        {
            voice.player->setSource(QUrl::fromLocalFile(path));
            voice.asset = path;
            force = true;
        }
        const qint64 position =
            qRound64(double(m_frame - start + c.value("source_in_frame").toInt()) * 1000 / m_project.fps());
        if (force || qAbs(voice.player->position() - position) > 200)
            voice.player->setPosition(position);
        const double local = double(m_frame - start) / m_project.fps(),
                     duration = double(c.value("duration_frames").toInt()) / m_project.fps();
        double fade = 1;
        const double fadeIn = c.value("fade_in").toDouble(), fadeOut = c.value("fade_out").toDouble();
        if (fadeIn > 0)
            fade = qMin(fade, local / fadeIn);
        if (fadeOut > 0)
            fade = qMin(fade, (duration - local) / fadeOut);
        voice.output->setVolume(float(qBound(0.0, c.value("gain").toDouble(1) * fade, 1.0)));
        if (m_playTimer.isActive())
            voice.player->play();
        else
            voice.player->pause();
    }
    for (auto i = m_voices.begin(); i != m_voices.end();)
    {
        if (!active.contains(i.key()))
        {
            i->player->deleteLater();
            i->output->deleteLater();
            i = m_voices.erase(i);
        }
        else
            ++i;
    }
}
void MainWindow::selectClip(const QString &id)
{
    m_clip = id;
    const auto c = findItem(m_project.items("clips"), id);
    auto track = findItem(m_project.items("tracks"), c.value("track_id").toString());
    auto asset = findItem(m_project.items("assets"), c.value("asset_id").toString());
    auto rig = findItem(m_project.items("characters"), c.value("rig_id").toString());
    m_inspectorSelected->setText(c.isEmpty() ? tr("Select a clip")
                                             : asset.value("name").toString(rig.value("name").toString(
                                                   track.value("name").toString())));
    m_inspectorAudio->setVisible(track.value("kind") == "audio" || track.value("kind") == "dialogue");
    m_inspectorRig->setVisible(track.value("kind") == "character" || track.value("kind") == "dialogue");
    m_start->setValue(c.value("start_frame").toInt());
    m_duration->setValue(c.value("duration_frames").toInt());
    m_source->setValue(c.value("source_in_frame").toInt());
    m_x->setValue(c.value("x").toDouble());
    m_y->setValue(c.value("y").toDouble());
    m_scale->setValue(c.value("scale").toDouble(1));
    m_rotation->setValue(c.value("rotation").toDouble());
    m_opacity->setValue(c.value("opacity").toDouble(1));
    m_gain->setValue(c.value("gain").toDouble(1));
    m_fadeIn->setValue(c.value("fade_in").toDouble());
    m_fadeOut->setValue(c.value("fade_out").toDouble());
}
void MainWindow::writeInspector(bool keyframe)
{
    auto c = findItem(m_project.items("clips"), m_clip);
    if (c.isEmpty())
        return;
    QJsonObject transform{{"x", m_x->value()},
                          {"y", m_y->value()},
                          {"scale", m_scale->value()},
                          {"rotation", m_rotation->value()},
                          {"opacity", m_opacity->value()}};
    if (keyframe)
    {
        auto keys = c.value("keyframes").toArray();
        transform["frame"] = qMax(0, m_frame - c.value("start_frame").toInt());
        transform["hold"] = m_interpolation->currentIndex() == 1;
        QJsonArray result;
        for (const auto &v : keys)
            if (v.toObject().value("frame") != transform.value("frame"))
                result.append(v);
        result.append(transform);
        c["keyframes"] = result;
    }
    else
    {
        for (auto it = transform.begin(); it != transform.end(); ++it)
            c[it.key()] = it.value();
        c["start_frame"] = m_start->value();
        c["duration_frames"] = m_duration->value();
        c["source_in_frame"] = m_source->value();
        c["gain"] = m_gain->value();
        c["fade_in"] = m_fadeIn->value();
        c["fade_out"] = m_fadeOut->value();
    }
    m_project.updateClip(c, keyframe ? tr("Set keyframe") : tr("Edit clip"));
}
void MainWindow::updateJob(const QJsonObject &job)
{
    if (!m_project.isOpen())
    {
        QSettings s;
        auto jobs = QJsonDocument::fromJson(s.value("global/jobs").toByteArray()).array();
        s.setValue("global/jobs", QJsonDocument(replace(jobs, job)).toJson());
        refreshPage();
        return;
    }
    m_project.recordJob(job);
}
} // namespace Studio
