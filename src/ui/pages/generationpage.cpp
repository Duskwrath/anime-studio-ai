#include "pagehelpers.h"
#include <QVideoWidget>
#include <QRandomGenerator>
namespace Studio
{
QWidget *MainWindow::generation(bool video)
{
    QVBoxLayout *outer;
    const int index = video ? 1 : 0;
    auto *w = page(video ? tr("Video AI") : tr("Image AI (Text to Image)"), {}, &outer);
    auto *columns = new QHBoxLayout;
    outer->addLayout(columns, 1);
    columns->setSpacing(10);
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    auto *pane = new QWidget;
    pane->setObjectName("compactFields");
    auto *l = new QVBoxLayout(pane);
    auto *f = new QFormLayout;
    f->setSpacing(6);
    auto *mode = new QComboBox;
    mode->addItem(video ? tr("Text to Video") : tr("Text to Image"), video ? "text" : "image");
    if (video)
        mode->addItem(tr("Reference to Video"), "reference");
    if (video)
    {
        auto *tabs = new QTabBar;
        tabs->addTab(tr("Text to Video"));
        tabs->addTab(tr("Reference to Video"));
        tabs->setExpanding(true);
        tabs->setDrawBase(false);
        l->addWidget(tabs);
        connect(tabs, &QTabBar::currentChanged, mode, &QComboBox::setCurrentIndex);
    }
    else
        mode->hide();
    auto *prompt = new QPlainTextEdit;
    prompt->setPlaceholderText(tr("Describe the original scene…"));
    prompt->setMaximumHeight(80);
    l->addWidget(new QLabel(tr("Prompt")));
    l->addWidget(prompt);
    auto *negative = new QPlainTextEdit;
    negative->setMaximumHeight(55);
    l->addWidget(new QLabel(tr("Negative Prompt")));
    l->addWidget(negative);
    auto path = [&](const QString &label)
    {
        auto *container = new QWidget;
        auto *r = new QHBoxLayout(container);
        r->setContentsMargins(0, 0, 0, 0);
        auto *field = new QLineEdit;
        auto *browse = new QPushButton;
        browse->setIcon(studioIcon("folder"));
        browse->setToolTip(label);
        r->addWidget(field, 1);
        r->addWidget(browse);
        connect(browse, &QPushButton::clicked, this,
                [this, field, label]
                {
                    auto name = QFileDialog::getOpenFileName(this, label);
                    if (!name.isEmpty())
                        field->setText(name);
                });
        f->addRow(label, container);
        return field;
    };
    auto *catalog = new QComboBox;
    catalog->addItem(tr("Choose registered model…"), QString{});
    f->addRow(tr("Model catalog"), catalog);
    auto *model = path(tr("Model file"));
    auto *encoder = video ? path(tr("Text encoder")) : nullptr;
    auto *vae = video ? path(tr("VAE")) : nullptr;
    auto *ref = video ? path(tr("Reference image")) : nullptr;
    auto refreshCatalog = [=]
    {
        const auto previous = catalog->currentData();
        QSignalBlocker blocker(catalog);
        catalog->clear();
        catalog->addItem(QObject::tr("Choose registered model…"), QString{});
        for (auto v : modelCatalog())
        {
            auto a = v.toObject();
            auto kind = a.value("type").toString();
            auto path = a.value("path").toString();
            if (!QFileInfo::exists(path) || !a.value("verified").toBool())
                continue;
            if (video && kind.contains("Video", Qt::CaseInsensitive))
                catalog->addItem(a.value("name").toString(), path);
            else if (!video && (kind.contains("Image", Qt::CaseInsensitive) || kind == "Checkpoint"))
                catalog->addItem(a.value("name").toString(), path);
            if (video && kind == "Text encoder" && encoder->text().isEmpty())
                encoder->setText(path);
            if (video && kind == "VAE" && vae->text().isEmpty())
                vae->setText(path);
        }
        catalog->setCurrentIndex(qMax(0, catalog->findData(previous)));
    };
    refreshCatalog();
    connect(catalog, &QComboBox::currentIndexChanged, this,
            [model, catalog]
            {
                const auto path = catalog->currentData().toString();
                if (!path.isEmpty())
                    model->setText(path);
            });
    connect(m_navigation, &QListWidget::currentRowChanged, catalog,
            [refreshCatalog, index](int row)
            {
                if (row == index + 5)
                    refreshCatalog();
            });
    auto *backend = new QLabel(tr("Local engine build"));
    backend->setObjectName("muted");
    f->addRow(tr("Backend"), backend);
    auto *referencePreview = previewLabel(tr("Reference image"), 70);
    referencePreview->setMaximumHeight(120);
    if (video)
    {
        l->insertWidget(1, referencePreview);
        referencePreview->hide();
        f->setRowVisible(ref->parentWidget(), false);
        connect(mode, &QComboBox::currentIndexChanged, this,
                [referencePreview, f, ref](int i)
                {
                    referencePreview->setVisible(i == 1);
                    f->setRowVisible(ref->parentWidget(), i == 1);
                });
        connect(ref, &QLineEdit::textChanged, this, [this, referencePreview](const QString &path)
                { previewMedia(this, referencePreview, path, "image"); });
    }
    else
        referencePreview->deleteLater();
    auto *profile = new QComboBox;
    profile->addItems({tr("Low Memory Mode"), tr("Standard")});
    profile->setCurrentIndex(QSettings().value("engine/low_memory", true).toBool() ? 0 : 1);
    f->addRow(tr("Profile"), profile);
    connect(profile, &QComboBox::currentIndexChanged, this,
            [](int i) { QSettings().setValue("engine/low_memory", i == 0); });
    auto integer = [](int value, int min, int max)
    {
        auto *s = new QSpinBox;
        s->setRange(min, max);
        s->setValue(value);
        s->setMinimumWidth(54);
        s->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        return s;
    };
    auto *width = integer(512, 64, 2048), *height = integer(video ? 288 : 512, 64, 2048),
         *frames = video ? integer(17, 5, 257) : nullptr, *fps = video ? integer(16, 1, 60) : nullptr,
         *steps = integer(20, 1, 150), *seed = integer(42, 0, 2147483647);
    auto pair = [f](const QString &label, QWidget *first, const QString &label2, QWidget *second)
    {
        auto *container = new QWidget;
        auto *r = new QHBoxLayout(container);
        r->setContentsMargins(0, 0, 0, 0);
        r->setSpacing(5);
        r->addWidget(first, 1);
        r->addWidget(new QLabel(label2));
        r->addWidget(second, 1);
        f->addRow(label, container);
    };
    pair(tr("Width"), width, tr("Height"), height);
    if (video)
        pair(tr("Frames"), frames, tr("FPS"), fps);
    pair(tr("Steps"), steps, tr("Seed"), seed);
    auto *cfg = new QDoubleSpinBox;
    cfg->setRange(1, 30);
    cfg->setValue(video ? 6 : 7);
    f->addRow(tr("Guidance"), cfg);
    auto *sampler = new QComboBox;
    sampler->addItems({"euler", "euler_a", "heun", "dpm++2m"});
    f->addRow(tr("Sampler"), sampler);
    auto *randomSeed = new QPushButton(tr("Random seed"));
    connect(randomSeed, &QPushButton::clicked, this,
            [seed] { seed->setValue(QRandomGenerator::global()->bounded(2147483647)); });
    f->addRow(QString{}, randomSeed);
    l->addLayout(f);
    auto *estimate = new QLabel(video ? tr("Draft: 17 frames / 16 fps. Model compatibility must be tested.")
                                      : tr("Draft: 512 × 512. Model availability required."));
    estimate->setWordWrap(true);
    l->addWidget(estimate);
    if (video)
    {
        connect(frames, &QSpinBox::valueChanged, this,
                [estimate, frames, fps]
                {
                    estimate->setText(
                        QObject::tr("Predicted duration: %1 seconds. Experimental local inference.")
                            .arg(double(frames->value()) / fps->value(), 0, 'f', 2));
                });
        connect(fps, &QSpinBox::valueChanged, this,
                [estimate, frames, fps]
                {
                    estimate->setText(QObject::tr("Predicted duration: %1 seconds.")
                                          .arg(double(frames->value()) / fps->value(), 0, 'f', 2));
                });
    }
    auto parameters = [=]
    {
        QJsonObject p{{"mode", mode->currentData().toString()},
                      {"prompt", prompt->toPlainText()},
                      {"negative", negative->toPlainText()},
                      {"model", model->text()},
                      {"width", width->value()},
                      {"height", height->value()},
                      {"steps", steps->value()},
                      {"seed", seed->value()},
                      {"cfg", cfg->value()},
                      {"sampler", sampler->currentText()},
                      {"low_memory", profile->currentIndex() == 0}};
        if (video)
        {
            p["encoder"] = encoder->text();
            p["vae"] = vae->text();
            p["reference"] = ref->text();
            p["fps"] = fps->value();
            p["frames"] = frames->value();
        }
        return p;
    };
    auto *commands = new QHBoxLayout;
    struct ProbeState
    {
        QString engine, help;
        bool pending = false;
    };
    auto probeState = std::make_shared<ProbeState>();
    auto startProbe = [this, probeState, backend, estimate]
    {
        QString engine = executable("sd-cli");
        if (engine.isEmpty())
        {
            backend->setText(tr("Unavailable"));
            return;
        }
        if (probeState->engine == engine && (!probeState->help.isEmpty() || probeState->pending))
            return;
        probeState->engine = engine;
        probeState->help.clear();
        probeState->pending = true;
        backend->setText(tr("Detecting…"));
        auto *watcher = new QFutureWatcher<QString>(this);
        connect(watcher, &QFutureWatcher<QString>::finished, backend,
                [watcher, probeState, engine, backend, estimate]
                {
                    auto help = watcher->result();
                    watcher->deleteLater();
                    if (probeState->engine != engine)
                        return;
                    probeState->pending = false;
                    probeState->help = help;
                    backend->setText(help.contains("vulkan", Qt::CaseInsensitive)
                                         ? QObject::tr("Vulkan advertised")
                                     : help.isEmpty() ? QObject::tr("Unavailable")
                                                      : QObject::tr("Detected engine build"));
                    if (help.isEmpty())
                        estimate->setText(QObject::tr("Could not inspect the local engine."));
                });
        watcher->setFuture(QtConcurrent::run([engine] { return engineHelp(engine); }));
    };
    connect(m_navigation, &QListWidget::currentRowChanged, backend,
            [startProbe, index](int row)
            {
                if (row == index + 5)
                    startProbe();
            });
    button(commands, tr("Validate"), this,
           [this, parameters, estimate, probeState, startProbe]
           {
               startProbe();
               auto engine = executable("sd-cli");
               if (engine.isEmpty())
               {
                   estimate->setText(tr("Local engine missing. Configure it in Settings."));
                   return;
               }
               QString error;
               if (probeState->pending || probeState->help.isEmpty())
               {
                   estimate->setText(
                       tr("Checking engine capabilities. Try Validate again when detection completes."));
                   return;
               }
               auto args = diffusionArguments(parameters(), "preview.png", probeState->help, &error);
               estimate->setText(args.isEmpty() ? error : tr("✓ Parameters and engine flags validated."));
           });
    auto *generate = button(
        commands, tr("Generate"), this,
        [=, this]
        {
            if (m_exportWatcher.isRunning())
            {
                showError(tr("Wait for the active export before starting inference."));
                return;
            }
            if (!m_project.isOpen())
            {
                showError(tr("Create a project first."));
                return;
            }
            const auto engine = executable("sd-cli");
            if (engine.isEmpty())
            {
                showError(tr("Install stable-diffusion.cpp or configure sd-cli in Settings."));
                return;
            }
            startProbe();
            if (probeState->pending || probeState->help.isEmpty())
            {
                showError(tr("Wait for local engine capability detection, then generate."));
                return;
            }
            const auto help = probeState->help;
            QJsonObject p = parameters();
            const auto directory = QDir(m_project.directory()).filePath("generated/.pending-" + uid());
            QDir().mkpath(directory);
            const auto output = QDir(directory).filePath(video ? "result.avi" : "result.png");
            QString error;
            auto args = diffusionArguments(p, output, help, &error);
            if (args.isEmpty())
            {
                showError(error);
                return;
            }
            JobRequest job;
            job.name = video ? tr("Generate video") : tr("Generate image");
            job.program = engine;
            job.arguments = args;
            job.output = output;
            job.parameters = p;
            job.verify = [video](const QString &path)
            {
                QString e;
                auto a = probeMedia(path, &e);
                if (a.isEmpty())
                    return e.isEmpty() ? QObject::tr("No valid media output.") : e;
                if (video && a.value("kind") != "video")
                    return QObject::tr("Engine output is not a recognized video. Configure an engine build "
                                       "supporting video output.");
                return QString{};
            };
            job.success = [this, p, video](const QString &output)
            {
                if (!video)
                {
                    importFile(output, false, p);
                    return;
                }
                const auto normalized = QDir(QFileInfo(output).absolutePath()).filePath("normalized.mp4");
                JobRequest transcode;
                transcode.name = tr("Normalize generated clip");
                transcode.program = executable("ffmpeg");
                transcode.arguments = {"-y",      "-i",      output,
                                       "-an",     "-vf",     "fps=" + QString::number(m_project.fps()),
                                       "-c:v",    "libx264", "-pix_fmt",
                                       "yuv420p", normalized};
                transcode.output = normalized;
                transcode.parameters = p;
                transcode.verify = [](const QString &path)
                {
                    QString error;
                    const auto media = probeMedia(path, &error);
                    return media.value("kind") == "video"
                               ? QString{}
                               : (error.isEmpty() ? QObject::tr("Invalid video") : error);
                };
                transcode.success = [this, p](const QString &path) { importFile(path, false, p); };
                m_jobs.enqueue(transcode);
            };
            m_jobs.enqueue(job);
            estimate->setText(tr("Queued. Monitor progress in Job Queue."));
        },
        true);
    auto validateAvailability = [this, model, generate, estimate]
    {
        bool registered = false;
        for (const auto &v : modelCatalog())
        {
            auto a = v.toObject();
            if (a.value("verified").toBool() &&
                QFileInfo(a.value("path").toString()).canonicalFilePath() ==
                    QFileInfo(model->text()).canonicalFilePath() &&
                !model->text().isEmpty())
            {
                registered = true;
                break;
            }
        }
        bool ready = registered && QFileInfo::exists(model->text()) && !executable("sd-cli").isEmpty();
        generate->setEnabled(ready);
        if (!ready)
            estimate->setText(tr("Register an installed model and configure a local engine to generate."));
    };
    connect(model, &QLineEdit::textChanged, this, validateAvailability);
    validateAvailability();
    connect(m_navigation, &QListWidget::currentRowChanged, generate,
            [validateAvailability](int) { validateAvailability(); });
    button(l, tr("Model Manager"), this, [this] { m_navigation->setCurrentRow(10); });
    button(l, tr("Import result manually"), this, [this] { importAssets(); });
    l->addStretch();
    scroll->setWidget(pane);
    scroll->setMinimumWidth(390);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *parameterPanel = card(columns, {}, 2);
    parameterPanel->parentWidget()->setMinimumWidth(418);
    parameterPanel->addWidget(scroll, 1);
    parameterPanel->addLayout(commands);
    auto *results = new QVBoxLayout;
    columns->addLayout(results, 4);
    auto *preview = card(results, {}, 3);
    auto *viewStack = new QStackedWidget;
    m_generationPreview[index] = previewLabel(tr("Generated output preview"), 230);
    viewStack->addWidget(m_generationPreview[index]);
    QVideoWidget *movie = nullptr;
    if (video)
    {
        movie = new QVideoWidget;
        movie->setMinimumHeight(230);
        viewStack->addWidget(movie);
    }
    preview->addWidget(viewStack, 1);
    auto *transport = row(preview);
    auto *play = button(transport, tr("Play"), this,
                        [this, index, viewStack, movie]
                        {
                            auto *item = m_generationHistory[index]->currentItem();
                            if (!item)
                                return;
                            auto path = m_project.assetPath(item->data(Qt::UserRole).toString());
                            if (movie)
                            {
                                viewStack->setCurrentWidget(movie);
                                m_mediaPlayer->setVideoOutput(movie);
                                m_mediaPlayer->setSource(QUrl::fromLocalFile(path));
                                m_mediaPlayer->play();
                            }
                            else
                                QDesktopServices::openUrl(QUrl::fromLocalFile(path));
                        });
    Q_UNUSED(play);
    if (video)
    {
        button(transport, tr("Stop"), this,
               [this, viewStack]
               {
                   m_mediaPlayer->stop();
                   viewStack->setCurrentIndex(0);
               });
    }
    m_generationDetails[index] = new QLabel;
    m_generationDetails[index]->setObjectName("muted");
    transport->addWidget(m_generationDetails[index], 1);
    auto *history = card(results, tr("Result History"), 2);
    m_generationHistory[index] = new QListWidget;
    m_generationHistory[index]->setObjectName("resultCards");
    configureCards(m_generationHistory[index], {180, 100}, {200, 145});
    history->addWidget(m_generationHistory[index], 1);
    connect(m_generationHistory[index], &QListWidget::currentItemChanged, this,
            [this, index, viewStack](QListWidgetItem *item)
            {
                if (!item)
                    return;
                m_mediaPlayer->stop();
                viewStack->setCurrentIndex(0);
                auto id = item->data(Qt::UserRole).toString();
                auto a = findItem(m_project.items("assets"), id);
                previewMedia(this, m_generationPreview[index], m_project.assetPath(id),
                             a.value("kind").toString());
                m_generationDetails[index]->setText(QString("%1   |   %2 × %3")
                                                        .arg(a.value("name").toString())
                                                        .arg(a.value("width").toInt())
                                                        .arg(a.value("height").toInt()));
            });
    auto *historyButtons = row(history);
    button(
        historyButtons, tr("Add to Scene"), this,
        [this, index]
        {
            if (auto *item = m_generationHistory[index]->currentItem())
            {
                addToTimeline(item->data(Qt::UserRole).toString());
                m_navigation->setCurrentRow(1);
            }
        },
        true);
    button(historyButtons, tr("Reuse settings"), this,
           [=, this]
           {
               auto *item = m_generationHistory[index]->currentItem();
               if (!item)
                   return;
               auto p = findItem(m_project.items("assets"), item->data(Qt::UserRole).toString())
                            .value("provenance")
                            .toObject();
               prompt->setPlainText(p.value("prompt").toString());
               negative->setPlainText(p.value("negative").toString());
               model->setText(p.value("model").toString());
               width->setValue(p.value("width").toInt(512));
               height->setValue(p.value("height").toInt(video ? 288 : 512));
               seed->setValue(p.value("seed").toInt(42));
               steps->setValue(p.value("steps").toInt(20));
               cfg->setValue(p.value("cfg").toDouble(7));
               sampler->setCurrentText(p.value("sampler").toString("euler"));
               if (video)
               {
                   encoder->setText(p.value("encoder").toString());
                   vae->setText(p.value("vae").toString());
                   ref->setText(p.value("reference").toString());
                   fps->setValue(p.value("fps").toInt(16));
                   frames->setValue(p.value("frames").toInt(17));
                   mode->setCurrentIndex(qMax(0, mode->findData(p.value("mode").toString())));
               }
           });
    if (video)
    {
        auto *queue = card(columns, tr("Queue"), 1);
        queue->parentWidget()->setMinimumWidth(205);
        auto *queueState = new QLabel(tr("No active job"));
        queueState->setWordWrap(true);
        queue->addWidget(queueState);
        connect(
            &m_jobs, &JobManager::updated, queueState, [queueState](const QJsonObject &job)
            { queueState->setText(job.value("name").toString() + "\n" + job.value("state").toString()); });
        queue->addStretch();
        button(queue, tr("Job Queue"), this, [this] { m_navigation->setCurrentRow(9); });
        button(queue, tr("Cancel"), this, [this] { m_jobs.cancel(); });
    }

    return w;
}
void MainWindow::refreshGenerationHistory(bool video)
{
    int index = video ? 1 : 0;
    auto *history = m_generationHistory[index];
    if (!history)
        return;
    const auto selected =
        history->currentItem() ? history->currentItem()->data(Qt::UserRole).toString() : QString{};
    QSignalBlocker guard(history);
    history->clear();
    for (const auto &v : m_project.items("assets"))
    {
        auto a = v.toObject();
        auto p = a.value("provenance").toObject();
        if (p.value("prompt").toString().isEmpty() || a.value("kind") != (video ? "video" : "image"))
            continue;
        auto id = a.value("id").toString();
        auto *item = new QListWidgetItem(QString("%1\n%2 × %3  •  Seed %4")
                                             .arg(a.value("name").toString())
                                             .arg(a.value("width").toInt())
                                             .arg(a.value("height").toInt())
                                             .arg(p.value("seed").toInt()),
                                         history);
        item->setData(Qt::UserRole, id);
        setCardIcon(history, item, m_project.assetPath(id), a.value("kind").toString());
        if (id == selected)
            history->setCurrentItem(item);
    }
    if (history->count() && history->currentRow() < 0)
    {
        history->setCurrentRow(history->count() - 1);
        auto id = history->currentItem()->data(Qt::UserRole).toString();
        auto a = findItem(m_project.items("assets"), id);
        previewMedia(this, m_generationPreview[index], m_project.assetPath(id), a.value("kind").toString());
        m_generationDetails[index]->setText(a.value("name").toString());
    }
}
} // namespace Studio
