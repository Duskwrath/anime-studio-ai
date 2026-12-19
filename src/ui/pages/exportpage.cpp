#include "pagehelpers.h"
namespace Studio
{
QWidget *MainWindow::exportPage()
{
    QVBoxLayout *l;
    auto *w = page(tr("Export"), tr("Export your scene or project to a video file."), &l);
    auto *columns = new QHBoxLayout;
    l->addLayout(columns, 1);
    auto *left = card(columns, tr("Render Preview"), 3);
    m_exportPreview = previewLabel(tr("Create a project to preview the export"), 250);
    left->addWidget(m_exportPreview, 1);
    auto *transport = row(left);
    button(transport, tr("Play"), this, [this] { togglePlayback(); });
    button(transport, tr("Previous"), this, [this] { seek(m_frame - 1); });
    button(transport, tr("Next"), this, [this] { seek(m_frame + 1); });
    transport->addStretch();
    auto *right = card(columns, tr("Export Settings"), 2);
    auto *form = new QFormLayout;
    right->addLayout(form);
    m_exportScope = new QComboBox;
    m_exportScope->addItems({tr("Current scene"), tr("Whole project")});
    form->addRow(tr("Scope"), m_exportScope);
    m_exportFormat = new QComboBox;
    m_exportFormat->addItems({"MP4 (H.264 / AAC)", "WebM (VP9 / Opus)"});
    form->addRow(tr("Format"), m_exportFormat);
    m_exportResolution = new QComboBox;
    m_exportResolution->addItems({tr("Project size"), "854 × 480", "1280 × 720", "1920 × 1080"});
    form->addRow(tr("Resolution"), m_exportResolution);
    auto *fps = new QLabel(tr("Project FPS"));
    form->addRow(tr("Frame rate"), fps);
    connect(&m_project, &Project::changed, fps,
            [this, fps] { fps->setText(QString("%1 FPS").arg(m_project.fps())); });
    form->addRow(tr("Audio"), new QLabel(tr("Stereo · 48 kHz")));
    m_exportFirst = new QSpinBox;
    m_exportFirst->setRange(0, 9999999);
    m_exportCount = new QSpinBox;
    m_exportCount->setRange(1, 9999999);
    form->addRow(tr("Start frame"), m_exportFirst);
    form->addRow(tr("Frame count"), m_exportCount);
    m_exportDestination = new QLineEdit;
    m_exportDestination->setPlaceholderText(tr("Choose destination…"));
    auto *pathRow = new QWidget;
    auto *pathLayout = new QHBoxLayout(pathRow);
    pathLayout->setContentsMargins(0, 0, 0, 0);
    pathLayout->addWidget(m_exportDestination, 1);
    button(pathLayout, tr("Browse"), this,
           [this]
           {
               auto filter = m_exportFormat->currentIndex() == 0 ? tr("MP4 (*.mp4)") : tr("WebM (*.webm)");
               auto p = QFileDialog::getSaveFileName(this, tr("Export destination"),
                                                     m_exportDestination->text(), filter);
               if (!p.isEmpty())
                   m_exportDestination->setText(p);
           });
    form->addRow(tr("Destination"), pathRow);
    auto *qualityWidget = new QWidget;
    auto *qualityLayout = new QHBoxLayout(qualityWidget);
    qualityLayout->setContentsMargins(0, 0, 0, 0);
    auto *qualitySlider = new QSlider(Qt::Horizontal);
    qualitySlider->setRange(0, 51);
    qualitySlider->setValue(20);
    m_exportQuality = new QSpinBox;
    m_exportQuality->setRange(0, 51);
    m_exportQuality->setValue(20);
    qualityLayout->addWidget(qualitySlider, 1);
    qualityLayout->addWidget(m_exportQuality);
    connect(qualitySlider, &QSlider::valueChanged, m_exportQuality, &QSpinBox::setValue);
    connect(m_exportQuality, &QSpinBox::valueChanged, qualitySlider, &QSlider::setValue);
    form->addRow(tr("Quality (CRF)"), qualityWidget);
    m_exportEstimate = new QLabel(tr("Select a project to calculate the range."));
    m_exportEstimate->setWordWrap(true);
    m_exportEstimate->setObjectName("chip");
    right->addWidget(m_exportEstimate);
    auto estimate = [this]
    {
        m_exportEstimate->setText(
            tr("Estimated duration: %1\nQuality CRF %2 · verified after encoding")
                .arg(durationText(double(m_exportCount->value()) / qMax(1, m_project.fps())))
                .arg(m_exportQuality->value()));
    };
    connect(m_exportCount, &QSpinBox::valueChanged, this, estimate);
    connect(m_exportQuality, &QSpinBox::valueChanged, this, estimate);
    connect(m_exportScope, &QComboBox::currentIndexChanged, this, [this] { refreshExportOptions(); });
    connect(m_exportFormat, &QComboBox::currentIndexChanged, this,
            [this]
            {
                const auto path = m_exportDestination->text();
                if (!path.isEmpty())
                    m_exportDestination->setText(
                        QDir(QFileInfo(path).absolutePath())
                            .filePath(QFileInfo(path).completeBaseName() +
                                      (m_exportFormat->currentIndex() == 0 ? ".mp4" : ".webm")));
            });
    right->addStretch();
    m_exportProgress = new QProgressBar;
    m_exportProgress->setRange(0, 100);
    m_exportProgress->setValue(0);
    right->addWidget(m_exportProgress);
    auto *buttons = row(right);
    button(buttons, tr("Cancel"), this, [this] { m_cancelExport = true; });
    button(buttons, tr("Export"), this, [this] { startExport(); }, true);
    return w;
}
void MainWindow::refreshExportOptions()
{
    if (!m_exportScope || !m_project.isOpen())
        return;
    int duration = m_exportScope->currentIndex() == 0 ? m_project.duration() : m_project.projectDuration();
    duration = qMax(1, duration);
    m_exportFirst->setRange(0, duration - 1);
    m_exportCount->setRange(1, duration);
    m_exportCount->setValue(duration - m_exportFirst->value());
    const auto current = m_exportDestination->text();
    if (current.isEmpty() || !current.startsWith(m_project.directory()))
        m_exportDestination->setText(
            QDir(m_project.directory())
                .filePath("exports/" + m_project.data().value("title").toString().replace('/', '_') +
                          (m_exportFormat->currentIndex() == 0 ? ".mp4" : ".webm")));
    if (!m_lastPreview.isNull())
        m_exportPreview->setPixmap(
            QPixmap::fromImage(m_lastPreview)
                .scaled(m_exportPreview->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
}
void MainWindow::startExport()
{
    if (!m_project.isOpen())
    {
        showError(tr("Create or open a project first."));
        return;
    }
    if (m_navigation->currentRow() != 11)
    {
        m_navigation->setCurrentRow(11);
        return;
    }
    if (m_exportWatcher.isRunning())
        return;
    if (m_jobs.busy())
    {
        showError(tr("Wait for the active engine job before exporting."));
        return;
    }
    auto output = m_exportDestination->text().trimmed();
    if (output.isEmpty())
    {
        showError(tr("Choose an export destination."));
        return;
    }
    const auto ext = m_exportFormat->currentIndex() == 0 ? "mp4" : "webm";
    if (QFileInfo(output).suffix().toLower() != ext)
        output += "." + QString(ext);
    if (QFileInfo::exists(output) &&
        QMessageBox::question(this, tr("Overwrite export"), tr("Replace the existing video file?"),
                              QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes)
        return;
    if (!QDir().mkpath(QFileInfo(output).absolutePath()))
    {
        showError(tr("Cannot create export directory."));
        return;
    }
    QSize size = m_project.size();
    if (m_exportResolution->currentIndex() > 0)
    {
        auto p = m_exportResolution->currentText().split(" × ");
        size = {p[0].toInt(), p[1].toInt()};
    }
    const bool whole = m_exportScope->currentIndex() == 1;
    const auto total = whole ? m_project.projectDuration() : m_project.duration();
    for (const auto &v : m_project.items("clips"))
    {
        auto c = v.toObject();
        if (!whole && c.value("scene_id").toString() != m_project.sceneId())
            continue;
        const auto aid = c.value("asset_id").toString();
        if (!aid.isEmpty() && !QFileInfo::exists(m_project.assetPath(aid)))
        {
            showError(tr("Relink missing media before exporting."));
            return;
        }
    }
    ExportRequest request{m_project.data(),
                          m_project.directory(),
                          whole ? QString{} : m_project.sceneId(),
                          output,
                          size,
                          m_exportFirst->value(),
                          qMin(m_exportCount->value(), total - m_exportFirst->value()),
                          m_exportQuality->value()};
    m_cancelExport = false;
    m_exportProgress->setValue(0);
    m_exportWatcher.setFuture(QtConcurrent::run(
        [this, request]
        {
            return exportMovie(request, m_cancelExport,
                               [this](int n)
                               {
                                   QMetaObject::invokeMethod(
                                       m_exportProgress, [this, n] { m_exportProgress->setValue(n); },
                                       Qt::QueuedConnection);
                               });
        }));
}
} // namespace Studio
