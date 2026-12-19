#include "pagehelpers.h"
namespace Studio
{
QWidget *MainWindow::queue()
{
    QVBoxLayout *l;
    auto *w = page(tr("Job Queue"),
                   tr("Manage and monitor local generation, audio processing, and model downloads."), &l);
    auto *filters = row(l);
    m_jobFilter = new QComboBox;
    m_jobFilter->addItems(
        {tr("All jobs"), "Queued", "Running", "Succeeded", "Failed", "Cancelled", "Interrupted"});
    filters->addWidget(m_jobFilter);
    connect(m_jobFilter, &QComboBox::currentIndexChanged, this, [this] { refreshPage(); });
    filters->addStretch();
    button(filters, tr("Cancel"), this, [this] { m_jobs.cancel(selectedId(m_jobsTable)); });
    button(filters, tr("Retry"), this, [this] { m_jobs.retry(selectedId(m_jobsTable)); });
    m_jobsTable = table(l, {tr("Job Name"), tr("Status"), tr("Progress"), tr("Elapsed"), tr("Details")});
    m_jobsTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_jobsTable->verticalHeader()->setDefaultSectionSize(42);
    auto *columns = new QHBoxLayout;
    l->addLayout(columns, 1);
    auto *details = card(columns, tr("Job Details"), 1);
    m_jobDetails = new QLabel(tr("Select a job to see its details."));
    m_jobDetails->setWordWrap(true);
    m_jobDetails->setTextInteractionFlags(Qt::TextSelectableByMouse);
    details->addWidget(m_jobDetails, 1);
    auto *terminal = card(columns, tr("Terminal Log"), 2);
    m_log = new QPlainTextEdit;
    m_log->setReadOnly(true);
    m_log->setMaximumBlockCount(500);
    m_log->setStyleSheet("font-family: monospace; font-size: 12px;");
    terminal->addWidget(m_log, 1);
    button(terminal, tr("Clear log view"), this, [this] { m_log->clear(); });
    connect(m_jobsTable, &QTableWidget::cellClicked, this,
            [this]
            {
                auto jobs =
                    m_project.isOpen()
                        ? m_project.items("jobs")
                        : QJsonDocument::fromJson(QSettings().value("global/jobs").toByteArray()).array();
                auto j = findItem(jobs, selectedId(m_jobsTable));
                m_log->setPlainText(j.value("log").toString());
                m_jobDetails->setText(QString("Job: %1\nState: %2\nOutput: %3\n\n%4")
                                          .arg(j.value("name").toString(), j.value("state").toString(),
                                               j.value("output").toString(), j.value("error").toString()));
            });
    return w;
}
QWidget *MainWindow::models()
{
    QVBoxLayout *l;
    auto *w =
        page(tr("Model manager"),
             tr("Register local checkpoints or download pinned Hugging Face files after confirmation."), &l);
    auto *r = row(l);
    auto *disk = new QLabel;
    disk->setObjectName("chip");
    QStorageInfo storage(QDir::homePath());
    disk->setText(tr("Available disk: %1 GiB free").arg(storage.bytesAvailable() / 1073741824.0, 0, 'f', 1));
    r->addWidget(disk);
    r->addStretch();
    button(
        r, tr("Register local"), this,
        [this]
        {
            auto path = QFileDialog::getOpenFileName(this, tr("Select model weights"));
            if (path.isEmpty())
                return;
            bool ok = false;
            auto license = QInputDialog::getText(this, tr("Model license"), tr("License / source"),
                                                 QLineEdit::Normal, {}, &ok);
            if (!ok || license.trimmed().isEmpty())
                return;
            auto type = QInputDialog::getItem(this, tr("Model type"), tr("Component"),
                                              {tr("Image checkpoint"), tr("Video diffusion"),
                                               tr("Text encoder"), tr("VAE"), tr("Audio / voice")},
                                              0, false, &ok);
            if (!ok)
                return;
            auto *watcher = new QFutureWatcher<QString>(this);
            statusBar()->showMessage(tr("Hashing model weights…"));
            connect(watcher, &QFutureWatcher<QString>::finished, this,
                    [this, watcher, path, license, type]
                    {
                        const auto checksum = watcher->result();
                        watcher->deleteLater();
                        if (checksum.isEmpty())
                        {
                            showError(tr("Cannot read model weights."));
                            return;
                        }
                        QSettings settings;
                        auto entries =
                            QJsonDocument::fromJson(settings.value("models/catalog").toByteArray()).array();
                        entries.append(QJsonObject{{"id", uid()},
                                                   {"path", path},
                                                   {"name", QFileInfo(path).fileName()},
                                                   {"license", license},
                                                   {"type", type},
                                                   {"sha256", checksum},
                                                   {"verified", true},
                                                   {"source", "Local file"}});
                        settings.setValue("models/catalog", QJsonDocument(entries).toJson());
                        refreshModels();
                        statusBar()->showMessage(tr("Model registered."), 4000);
                    });
            watcher->setFuture(QtConcurrent::run(
                [path]
                {
                    QFile file(path);
                    if (!file.open(QIODevice::ReadOnly))
                        return QString{};
                    QCryptographicHash hash(QCryptographicHash::Sha256);
                    if (!hash.addData(&file))
                        return QString{};
                    return QString::fromLatin1(hash.result().toHex());
                }));
        },
        true);
    button(r, tr("Unregister"), this,
           [this]
           {
               QSettings s;
               auto a = QJsonDocument::fromJson(s.value("models/catalog").toByteArray()).array();
               s.setValue("models/catalog", QJsonDocument(erase(a, selectedId(m_modelsTable))).toJson());
               refreshModels();
           });
    button(r, tr("Install Model"), this,
           [this]
           {
               const auto recommendation = findItem(modelCatalog(), selectedId(m_modelsTable));
               QDialog d(this);
               d.setWindowTitle(tr("Verified download"));
               QFormLayout form(&d);
               QLineEdit repo(recommendation.value("repo").toString()),
                   revision(recommendation.value("revision").toString()),
                   file(recommendation.value("file").toString()),
                   hash(recommendation.value("sha256").toString()),
                   license(recommendation.value("license").toString());
               QSpinBox mb;
               mb.setRange(1, 100000);
               mb.setValue(qMax(1, qCeil(recommendation.value("bytes").toDouble() / 1048576.)));
               form.addRow(tr("Repository (owner/name)"), &repo);
               form.addRow(tr("Commit SHA"), &revision);
               form.addRow(tr("Filename"), &file);
               form.addRow(tr("SHA-256"), &hash);
               form.addRow(tr("License"), &license);
               form.addRow(tr("Expected size (MiB)"), &mb);
               QDialogButtonBox buttons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
               form.addRow(&buttons);
               connect(&buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
               connect(&buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
               if (d.exec() != QDialog::Accepted)
                   return;
               if (license.text().isEmpty() || hash.text().size() != 64 || revision.text().size() != 40 ||
                   file.text().isEmpty())
               {
                   showError(tr("A pinned commit, full SHA-256 and license are required."));
                   return;
               }
               if (QMessageBox::question(this, tr("Download"),
                                         tr("Download approximately %1 MiB from Hugging Face?\nLicense: %2")
                                             .arg(mb.value())
                                             .arg(license.text())) != QMessageBox::Yes)
                   return;
               auto root = modelDirectory();
               QDir().mkpath(root);
               const auto worker = QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation))
                                       .filePath("model_download.py");
               QDir().mkpath(QFileInfo(worker).absolutePath());
               QFile s(":/workers/model_download.py"), dest(worker);
               if (!s.open(QIODevice::ReadOnly) || !dest.open(QIODevice::WriteOnly | QIODevice::Truncate))
               {
                   showError(tr("Cannot prepare download worker."));
                   return;
               }
               dest.write(s.readAll());
               dest.close();
               const auto output =
                   QDir(root).filePath(hash.text().left(12) + "-" + QFileInfo(file.text()).fileName());
               JobRequest job;
               job.name = tr("Download model");
               job.program = executable("python3");
               job.arguments = {worker,
                                "--repo",
                                repo.text(),
                                "--revision",
                                revision.text(),
                                "--file",
                                file.text(),
                                "--sha256",
                                hash.text(),
                                "--size",
                                QString::number(hash.text() == recommendation.value("sha256").toString() &&
                                                        recommendation.value("bytes").toDouble() > 0
                                                    ? qint64(recommendation.value("bytes").toDouble())
                                                    : qint64(mb.value()) * 1048576),
                                "--output",
                                output};
               job.output = output;
               job.parameters["resume_output"] = true;
               const auto lic = license.text(), source = repo.text(), rev = revision.text(),
                          checksum = hash.text(), type = recommendation.value("type").toString("Checkpoint"),
                          modelId = recommendation.value("id").toString(uid()),
                          modelName =
                              recommendation.value("name").toString(QFileInfo(file.text()).fileName());
               job.success = [this, lic, source, rev, checksum, type, modelId, modelName](const QString &path)
               {
                   QSettings settings;
                   auto a = QJsonDocument::fromJson(settings.value("models/catalog").toByteArray()).array();
                   a = replace(a, QJsonObject{{"id", modelId},
                                              {"name", modelName},
                                              {"path", path},
                                              {"license", lic},
                                              {"source", source},
                                              {"revision", rev},
                                              {"sha256", checksum},
                                              {"type", type},
                                              {"verified", true}});
                   settings.setValue("models/catalog", QJsonDocument(a).toJson());
                   refreshModels();
               };
               m_jobs.enqueue(job);
           });
    m_modelsTable = table(l, {tr("Model Name"), tr("Type"), tr("Format"), tr("Size"), tr("Status")});
    m_modelsTable->verticalHeader()->setDefaultSectionSize(42);
    m_modelsTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_modelsTable->horizontalHeader()->setStretchLastSection(false);
    m_modelsTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    auto *info = card(l, tr("Model Information"), 1);
    m_modelDetails = new QLabel(tr("Select a registered model to inspect source and license."));
    m_modelDetails->setWordWrap(true);
    m_modelDetails->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_modelDetails->setTextInteractionFlags(Qt::TextSelectableByMouse);
    info->addWidget(m_modelDetails, 1);
    connect(m_modelsTable, &QTableWidget::cellClicked, this,
            [this]
            {
                auto a = findItem(modelCatalog(), selectedId(m_modelsTable));
                m_modelDetails->setText(
                    QString("Name: %1\nSource: %2\nRevision: %3\nLicense: %4\nPath: %5\nSHA-256: %6")
                        .arg(a.value("name").toString(), a.value("source").toString(),
                             a.value("revision").toString(), a.value("license").toString(),
                             a.value("path").toString(), a.value("sha256").toString()));
            });
    button(info, tr("Wan VACE model guide"), this,
           []
           {
               QDesktopServices::openUrl(
                   QUrl("https://github.com/leejet/stable-diffusion.cpp/blob/master/docs/models/wan.md"));
           });
    refreshModels();
    return w;
}
void MainWindow::refreshModels()
{
    if (!m_modelsTable)
        return;
    QList<QStringList> rows;
    QStringList ids;
    for (const auto &v : modelCatalog())
    {
        auto a = v.toObject();
        ids << a.value("id").toString();
        QFileInfo file(a.value("path").toString());
        rows << QStringList{
            a.value("name").toString(), a.value("type").toString("Checkpoint"), file.suffix().toUpper(),
            QString("%1 GiB").arg((file.exists() ? double(file.size()) : a.value("bytes").toDouble()) /
                                      1073741824.0,
                                  0, 'f', 2),
            file.exists() ? (a.value("verified").toBool() ? tr("Installed") : tr("Unverified"))
            : a.value("recommended").toBool() ? tr("Available")
                                              : tr("Missing")};
    }
    fillTable(m_modelsTable, rows, ids);
    if (m_modelsTable->rowCount() && m_modelsTable->currentRow() < 0)
        m_modelsTable->selectRow(0);
    auto selected = findItem(modelCatalog(), selectedId(m_modelsTable));
    if (!selected.isEmpty() && m_modelDetails)
        m_modelDetails->setText(
            QString("Name: %1\nSource: %2\nRevision: %3\nLicense: %4\nPath: %5\nSHA-256: %6")
                .arg(selected.value("name").toString(), selected.value("source").toString(),
                     selected.value("revision").toString(), selected.value("license").toString(),
                     selected.value("path").toString(), selected.value("sha256").toString()));
}
QWidget *MainWindow::settings()
{
    QVBoxLayout *l;
    auto *w = page(tr("Settings"),
                   tr("Configure application, hardware, AI engines, paths, audio and appearance."), &l);
    auto *layout = new QHBoxLayout;
    l->addLayout(layout, 1);
    auto *navigation = new QListWidget;
    navigation->setFixedWidth(190);
    const QStringList names{tr("General"), tr("Hardware"), tr("AI Engines"),
                            tr("Paths"),   tr("Audio"),    tr("Appearance")};
    const QStringList icons{"settings", "gpu", "models", "folder", "audio", "image"};
    for (int i = 0; i < names.size(); ++i)
    {
        auto *item = new QListWidgetItem(studioIcon(icons[i]), names[i], navigation);
        item->setSizeHint({145, 42});
    }
    layout->addWidget(navigation);
    auto *pages = new QStackedWidget;
    layout->addWidget(pages, 1);
    connect(navigation, &QListWidget::currentRowChanged, pages, &QStackedWidget::setCurrentIndex);
    auto panel = [pages](const QString &title)
    {
        auto *p = new QWidget;
        p->setObjectName("panel");
        auto *lay = new QVBoxLayout(p);
        lay->setContentsMargins(18, 18, 18, 18);
        auto *h = new QLabel(title);
        h->setObjectName("sectionTitle");
        lay->addWidget(h);
        pages->addWidget(p);
        return lay;
    };
    auto *general = panel(tr("General"));
    auto *gform = new QFormLayout;
    general->addLayout(gform);
    auto *autosave = new QSpinBox;
    autosave->setRange(10, 300);
    autosave->setValue(QSettings().value("general/autosave_seconds", 30).toInt());
    gform->addRow(tr("Autosave interval (seconds)"), autosave);
    connect(autosave, &QSpinBox::valueChanged, this,
            [this](int seconds)
            {
                QSettings().setValue("general/autosave_seconds", seconds);
                m_autosave.setInterval(seconds * 1000);
            });
    general->addStretch();
    auto *hardware = panel(tr("Hardware Information"));
    m_diagnostics = new QPlainTextEdit(diagnostics());
    m_diagnostics->setReadOnly(true);
    hardware->addWidget(m_diagnostics, 1);
    auto refresh = [this]
    {
        m_diagnostics->setPlainText(diagnostics());
        auto *future = new QFutureWatcher<QString>(this);
        connect(future, &QFutureWatcher<QString>::finished, this,
                [this, future]
                {
                    m_diagnostics->appendPlainText(future->result());
                    future->deleteLater();
                });
        future->setFuture(QtConcurrent::run(
            []
            {
                QStringList results;
                for (const auto &name : {"vulkaninfo", "ffmpeg", "rhubarb", "sd-cli"})
                {
                    auto path = executable(name);
                    if (path.isEmpty())
                        continue;
                    auto r = runProcess(path,
                                        {QString(name) == "vulkaninfo" ? "--summary"
                                         : QString(name) == "ffmpeg"   ? "-version"
                                                                       : "--version"},
                                        15000);
                    results << QString::fromUtf8(r.output).left(3000) + r.error.left(800);
                }
                return results.join("\n");
            }));
    };
    button(hardware, tr("Refresh hardware / engines"), this, refresh, true);
    auto *engine = panel(tr("AI Engines"));
    auto *form = new QFormLayout;
    engine->addLayout(form);
    auto *low = new QCheckBox(tr("Enable low memory mode"));
    low->setChecked(QSettings().value("engine/low_memory", true).toBool());
    form->addRow(low);
    connect(low, &QCheckBox::toggled, this, [](bool b) { QSettings().setValue("engine/low_memory", b); });
    for (const auto &name : {"ffmpeg", "ffprobe", "rhubarb", "sd-cli", "vulkaninfo", "python3", "espeak-ng"})
    {
        auto *field = new QLineEdit(QSettings().value(QString("engines/") + name).toString());
        field->setPlaceholderText(executable(name));
        form->addRow(name, field);
        connect(field, &QLineEdit::editingFinished, this,
                [field, name] { QSettings().setValue(QString("engines/") + name, field->text()); });
    }
    button(engine, tr("Test Engine"), this,
           [navigation, refresh]
           {
               navigation->setCurrentRow(1);
               refresh();
           });
    button(engine, tr("Model Manager"), this, [this] { m_navigation->setCurrentRow(10); });
    engine->addStretch();
    auto *paths = panel(tr("Paths"));
    auto *pathsForm = new QFormLayout;
    paths->addLayout(pathsForm);
    auto *modelPath = new QLineEdit(QSettings().value("paths/models").toString());
    modelPath->setPlaceholderText(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) +
                                  "/models");
    pathsForm->addRow(tr("Model directory"), modelPath);
    connect(modelPath, &QLineEdit::editingFinished, this,
            [modelPath] { QSettings().setValue("paths/models", modelPath->text()); });
    button(paths, tr("Browse models directory"), this,
           [this, modelPath]
           {
               auto path = QFileDialog::getExistingDirectory(this, tr("Model directory"));
               if (!path.isEmpty())
               {
                   modelPath->setText(path);
                   QSettings().setValue("paths/models", path);
               }
           });
    paths->addStretch();
    auto *audio = panel(tr("Audio"));
    auto *audioForm = new QFormLayout;
    audio->addLayout(audioForm);
    auto *device = new QComboBox;
    for (auto d : QMediaDevices::audioInputs())
        device->addItem(d.description(), d.id());
    device->setCurrentIndex(qMax(0, device->findData(QSettings().value("audio/device").toByteArray())));
    audioForm->addRow(tr("Input device"), device);
    connect(device, &QComboBox::currentIndexChanged, this,
            [this, device]
            {
                QSettings().setValue("audio/device", device->currentData());
                if (m_audioDevice)
                    m_audioDevice->setCurrentIndex(qMax(0, m_audioDevice->findData(device->currentData())));
            });
    audioForm->addRow(tr("Recording format"), new QLabel(tr("PCM WAV · 48 kHz")));
    audio->addStretch();
    auto *appearance = panel(tr("Appearance"));
    auto *appearanceForm = new QFormLayout;
    appearance->addLayout(appearanceForm);
    appearanceForm->addRow(tr("Theme"), new QLabel(tr("Studio Dark · Lavender")));
    auto *font = new QSpinBox;
    font->setRange(10, 20);
    font->setValue(QSettings().value("appearance/fontSize", 13).toInt());
    appearanceForm->addRow(tr("Interface text size"), font);
    connect(font, &QSpinBox::valueChanged, this,
            [](int n)
            {
                QSettings().setValue("appearance/fontSize", n);
                auto sheet = qApp->styleSheet();
                auto match = QRegularExpression("font-size: [0-9]+px;").match(sheet);
                if (match.hasMatch())
                    sheet.replace(match.capturedStart(), match.capturedLength(),
                                  QString("font-size: %1px;").arg(n));
                qApp->setStyleSheet(sheet);
            });
    appearance->addStretch();
    auto *bottom = row(l);
    bottom->addStretch();
    button(
        bottom, tr("Save Settings"), this,
        [this]
        {
            QSettings().sync();
            statusBar()->showMessage(tr("Settings saved."), 3000);
        },
        true);
    navigation->setCurrentRow(2);
    return w;
}
} // namespace Studio
