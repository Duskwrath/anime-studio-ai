#include "pagehelpers.h"
#include "ui/widgets/cuestrip.h"
namespace Studio
{
QWidget *MainWindow::audio()
{
    QVBoxLayout *l;
    auto *w = page(tr("Audio Studio"), {}, &l);
    auto *tabs = new QTabBar;
    for (auto t : {"Record", "Edit", "Mix", "Effects"})
        tabs->addTab(tr(t));
    tabs->setExpanding(false);
    tabs->setDrawBase(false);
    l->addWidget(tabs);
    auto *record = card(l, tr("Recording"));
    auto *inputs = row(record);
    inputs->addWidget(new QLabel(tr("Input Device")));
    m_audioDevice = new QComboBox;
    for (const auto &device : QMediaDevices::audioInputs())
        m_audioDevice->addItem(device.description(), device.id());
    inputs->addWidget(m_audioDevice, 2);
    m_audioDevice->setCurrentIndex(
        qMax(0, m_audioDevice->findData(QSettings().value("audio/device").toByteArray())));
    auto *recordButton =
        button(inputs, tr("Record"), this,
               [this]
               {
                   if (!m_project.isOpen())
                   {
                       showError(tr("Create a project first."));
                       return;
                   }
                   if (m_recorder.active())
                       return;
                   auto devices = QMediaDevices::audioInputs();
                   QAudioDevice device;
                   for (auto d : devices)
                       if (d.id() == m_audioDevice->currentData().toByteArray())
                           device = d;
                   if (device.isNull())
                   {
                       showError(tr("No audio input device. Import a recording instead."));
                       return;
                   }
                   QString error;
                   auto path = QDir(m_project.directory()).filePath("audio/.recording-" + uid() + ".wav");
                   if (!m_recorder.start(device, path, &error))
                       showError(error);
               });
    recordButton->setObjectName("danger");
    button(inputs, tr("Pause / resume"), this, [this] { m_recorder.togglePause(); });
    button(inputs, tr("Stop"), this, [this] { m_recorder.stop(); });
    m_recordTime = new QLabel("00:00.0");
    inputs->addWidget(m_recordTime);
    m_recordState = new QLabel(tr("Ready"));
    inputs->addWidget(m_recordState);
    auto *meter = row(record);
    meter->addWidget(new QLabel(tr("Input Level")));
    m_audioLevel = new QProgressBar;
    m_audioLevel->setRange(0, 100);
    m_audioLevel->setValue(0);
    m_audioLevel->setTextVisible(false);
    m_audioLevel->setStyleSheet("QProgressBar::chunk {background:#62d68c;}");
    meter->addWidget(m_audioLevel, 1);
    auto *media = card(l, tr("Dialogue Tracks & Recordings"), 2);
    m_audioTable = table(media, {tr("Audio asset"), tr("Duration")});
    m_audioTable->setMinimumHeight(125);
    auto *waveform = previewLabel(tr("Select audio to see waveform"), 66);
    waveform->setMaximumHeight(90);
    media->addWidget(waveform);
    connect(m_audioTable, &QTableWidget::cellClicked, this, [this, waveform]
            { previewMedia(this, waveform, m_project.assetPath(selectedId(m_audioTable)), "audio"); });
    auto *actions = row(media);
    button(actions, tr("Import"), this, [this] { importAssets(); });
    button(actions, tr("Add to timeline"), this,
           [this]
           {
               addToTimeline(selectedId(m_audioTable));
               m_navigation->setCurrentRow(1);
           });
    button(actions, tr("Play"), this,
           [this]
           {
               auto path = m_project.assetPath(selectedId(m_audioTable));
               if (path.isEmpty())
                   return;
               m_mediaPlayer->setSource(QUrl::fromLocalFile(path));
               m_mediaPlayer->play();
           });
    button(actions, tr("Stop"), this, [this] { m_mediaPlayer->stop(); });
    auto *columns = new QHBoxLayout;
    l->addLayout(columns);
    auto *edit = card(columns, tr("Edit (Selected Region)"), 3);
    auto *form = new QFormLayout;
    edit->addLayout(form);
    auto *start = new QDoubleSpinBox;
    start->setRange(0, 36000);
    start->setDecimals(3);
    auto *end = new QDoubleSpinBox;
    end->setRange(0.01, 36000);
    end->setDecimals(3);
    end->setValue(1);
    auto *gain = new QDoubleSpinBox;
    gain->setRange(-36, 24);
    gain->setSuffix(" dB");
    auto *noise = new QCheckBox(tr("Noise reduction"));
    auto *norm = new QCheckBox(tr("Normalize loudness"));
    norm->setChecked(true);
    form->addRow(tr("Start (s)"), start);
    form->addRow(tr("End (s)"), end);
    form->addRow(tr("Gain"), gain);
    form->addRow(noise);
    form->addRow(norm);
    connect(m_audioTable, &QTableWidget::cellClicked, this,
            [this, start, end]
            {
                auto a = findItem(m_project.items("assets"), selectedId(m_audioTable));
                start->setValue(0);
                end->setValue(qMax(0.01, a.value("duration").toDouble()));
            });
    auto process = [=, this](const QString &destination, bool import)
    {
        auto id = selectedId(m_audioTable);
        if (id.isEmpty())
        {
            showError(tr("Select an audio recording first."));
            return;
        }
        if (end->value() <= start->value())
        {
            showError(tr("End must be after start."));
            return;
        }
        QStringList filters;
        filters << QString("volume=%1dB").arg(gain->value());
        if (noise->isChecked())
            filters << "afftdn";
        if (norm->isChecked())
            filters << "loudnorm";
        filters << "apad";
        JobRequest job;
        job.name = tr("Process audio");
        job.program = executable("ffmpeg");
        job.arguments = {"-y",
                         "-ss",
                         QString::number(start->value()),
                         "-i",
                         m_project.assetPath(id),
                         "-af",
                         filters.join(','),
                         "-t",
                         QString::number(end->value() - start->value()),
                         "-ar",
                         "48000",
                         "-ac",
                         "1",
                         "-c:a",
                         "pcm_s16le",
                         destination};
        job.output = destination;
        if (import)
            job.success = [this, id](const QString &path)
            { importFile(path, false, {{"parent_asset", id}, {"operation", "audio edit"}}); };
        m_jobs.enqueue(job);
    };
    button(
        edit, tr("Apply audio edit"), this,
        [this, process]
        {
            if (!m_project.isOpen())
                return;
            process(QDir(m_project.directory()).filePath("audio/.edit-" + uid() + ".wav"), true);
        },
        true);
    auto *exportBox = card(columns, tr("Export"), 1);
    exportBox->addWidget(new QLabel(tr("WAV (PCM 16-bit)")));
    button(
        exportBox, tr("Export WAV…"), this,
        [this, process]
        {
            auto output = QFileDialog::getSaveFileName(this, tr("Export WAV"), {}, tr("Wave (*.wav)"));
            if (output.isEmpty())
                return;
            if (!output.endsWith(".wav", Qt::CaseInsensitive))
                output += ".wav";
            process(output, false);
        },
        true);
    connect(tabs, &QTabBar::currentChanged, this,
            [record, media, edit](int i)
            {
                record->parentWidget()->setVisible(i == 0);
                media->parentWidget()->setVisible(true);
                edit->parentWidget()->setVisible(true);
            });
    button(l, tr("Offline TTS"), this,
           [this]
           {
               if (!m_project.isOpen())
                   return;
               const auto engine = executable("espeak-ng");
               if (engine.isEmpty())
               {
                   showError(tr("eSpeak NG is unavailable. Record or import dialogue."));
                   return;
               }
               auto result = runProcess(engine, {"--voices"});
               if (!result.ok)
               {
                   showError(result.error);
                   return;
               }
               QDialog d(this);
               d.setWindowTitle(tr("Offline voices"));
               QVBoxLayout lay(&d);
               QPlainTextEdit voices(QString::fromUtf8(result.output));
               voices.setReadOnly(true);
               lay.addWidget(&voices);
               QLineEdit voice("en");
               lay.addWidget(&voice);
               QPlainTextEdit text;
               lay.addWidget(&text);
               QDialogButtonBox b(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
               lay.addWidget(&b);
               connect(&b, &QDialogButtonBox::accepted, &d, &QDialog::accept);
               connect(&b, &QDialogButtonBox::rejected, &d, &QDialog::reject);
               if (d.exec() != QDialog::Accepted || text.toPlainText().trimmed().isEmpty())
                   return;
               if (!QString::fromUtf8(result.output).contains(voice.text()))
               {
                   showError(tr("Voice is not advertised by the installed engine."));
                   return;
               }
               auto output = QDir(m_project.directory()).filePath("audio/.tts-" + uid() + ".wav");
               JobRequest job;
               job.name = tr("Offline TTS");
               job.program = engine;
               job.arguments = {"-v", voice.text(), "-w", output, text.toPlainText()};
               job.output = output;
               job.success = [this](const QString &p) { importFile(p, false, {{"operation", "tts"}}); };
               m_jobs.enqueue(job);
           });
    return w;
}
QWidget *MainWindow::lipSync()
{
    QVBoxLayout *l;
    auto *w = page(tr("Lip Sync Editor"), {}, &l);
    auto *columns = new QHBoxLayout;
    l->addLayout(columns, 1);
    auto *left = card(columns, tr("Characters"), 2);
    m_lipCharacters = new QListWidget;
    m_lipCharacters->setIconSize({48, 48});
    left->addWidget(m_lipCharacters, 1);
    button(left, tr("Edit rig"), this,
           [this]
           {
               if (auto *item = m_lipCharacters->currentItem())
                   editCharacter(item->data(Qt::UserRole).toString());
           });
    auto *layers = new QTreeWidget;
    m_lipLayers = layers;
    layers->setHeaderHidden(true);
    auto *root = new QTreeWidgetItem(layers, {tr("Rig layers")});
    for (const auto &name : {"Head", "Eyes", "Body", "Mouth"})
    {
        auto *layer = new QTreeWidgetItem(root, {tr(name)});
        layer->setIcon(0, studioIcon("folder"));
        layer->setData(0, Qt::UserRole, QString(name).toLower());
        layer->setFlags(layer->flags() | Qt::ItemIsUserCheckable);
        layer->setCheckState(0, Qt::Checked);
    }
    layers->expandAll();
    connect(layers, &QTreeWidget::itemChanged, this,
            [this](QTreeWidgetItem *item, int)
            {
                if (!m_lipCharacters->currentItem())
                    return;
                auto key = item->data(0, Qt::UserRole).toString();
                if (key.isEmpty())
                    return;
                auto rig = findItem(m_project.items("characters"),
                                    m_lipCharacters->currentItem()->data(Qt::UserRole).toString());
                if (rig.isEmpty())
                    return;
                auto visibility = rig.value("layer_visibility").toObject();
                visibility[key] = item->checkState(0) == Qt::Checked;
                rig["layer_visibility"] = visibility;
                m_project.setItems("characters", replace(m_project.items("characters"), rig),
                                   tr("Rig layer visibility"));
            });
    left->addWidget(layers, 1);
    auto *center = new QVBoxLayout;
    columns->addLayout(center, 5);
    auto *view = card(center, {}, 2);
    m_lipPreview = previewLabel(tr("Select a speaker with a mapped rig"), 135);
    view->addWidget(m_lipPreview, 1);
    auto *transport = row(view);
    button(transport, tr("Play"), this,
           [this]
           {
               auto c = findItem(m_project.items("clips"), selectedId(m_lipTable));
               if (c.isEmpty())
                   return;
               seek(c.value("start_frame").toInt());
               if (!m_playTimer.isActive())
                   togglePlayback();
           });
    button(transport, tr("Previous"), this, [this] { seek(m_frame - 1); });
    button(transport, tr("Next"), this, [this] { seek(m_frame + 1); });
    transport->addStretch();
    auto *mouthMap = card(center, tr("Mouth Map"), 4);
    m_lipMouthMap = new QListWidget;
    m_lipMouthMap->setObjectName("mouthCards");
    configureCards(m_lipMouthMap, {118, 45}, {180, 76});
    m_lipMouthMap->setMinimumHeight(242);
    mouthMap->addWidget(m_lipMouthMap, 1);
    auto *right = card(columns, tr("Lip Sync"), 3);
    auto *form = new QFormLayout;
    right->addLayout(form);
    auto *analyzer = new QLabel(tr("Rhubarb (phonetic)"));
    analyzer->setWordWrap(true);
    form->addRow(tr("Analyzer"), analyzer);
    auto *notice =
        new QLabel(tr("Phonetic analysis (A, B, C, D, E, F, G, H, X). Review Burmese timing manually."));
    notice->setWordWrap(true);
    right->addWidget(notice);
    auto makeSpin = [&](const QString &label, double min, double max, double value)
    {
        auto *spin = new QDoubleSpinBox;
        spin->setRange(min, max);
        spin->setDecimals(3);
        spin->setSingleStep(0.01);
        spin->setValue(value);
        form->addRow(label, spin);
        return spin;
    };
    m_lipX = makeSpin(tr("Mouth anchor X"), -2, 3, 0.5);
    m_lipY = makeSpin(tr("Mouth anchor Y"), -2, 3, 0.5);
    m_lipScale = makeSpin(tr("Mouth scale"), 0.01, 5, 0.15);
    button(right, tr("Apply mouth anchor"), this,
           [this]
           {
               auto *item = m_lipCharacters->currentItem();
               if (!item)
                   return;
               auto r = findItem(m_project.items("characters"), item->data(Qt::UserRole).toString());
               r["mouth_x"] = (m_lipX->value() - 0.5) * m_project.size().width();
               r["mouth_y"] = (m_lipY->value() - 0.5) * m_project.size().height();
               r["mouth_scale"] = m_lipScale->value();
               m_project.setItems("characters", replace(m_project.items("characters"), r),
                                  tr("Mouth anchor"));
           });
    button(right, tr("Generate Cues"), this, [this] { startLipAnalysis(selectedId(m_lipTable)); }, true);
    auto *options = new QGroupBox(tr("Cue Options"));
    auto *optionLayout = new QVBoxLayout(options);
    m_lipMerge = new QCheckBox(tr("Merge short cues (<80 ms)"));
    m_lipMerge->setChecked(true);
    m_lipHold = new QCheckBox(tr("Hold last cue to end"));
    optionLayout->addWidget(m_lipMerge);
    optionLayout->addWidget(m_lipHold);
    right->addWidget(options);
    right->addStretch();
    auto *bottom = card(l, tr("Audio & Mouth Cues"));
    auto *bottomColumns = new QHBoxLayout;
    bottom->addLayout(bottomColumns, 1);
    auto *clips = new QVBoxLayout;
    bottomColumns->addLayout(clips, 2);
    m_lipTable = table(clips, {tr("Voice clip"), tr("Speaker"), tr("Cues")});
    m_lipTable->setMaximumHeight(118);
    auto *wave = new QVBoxLayout;
    bottomColumns->addLayout(wave, 5);
    m_lipWaveform = previewLabel(tr("Select a dialogue clip"), 48);
    m_lipWaveform->setMaximumHeight(68);
    wave->addWidget(m_lipWaveform);
    m_cueStrip = new CueStrip;
    wave->addWidget(m_cueStrip);
    m_cueStrip->seek = [this](int frame) { seek(frame); };
    auto *actions = row(bottom);
    actions->addStretch();
    button(actions, tr("Analyze"), this, [this] { startLipAnalysis(selectedId(m_lipTable)); });
    button(actions, tr("Edit Cues"), this, [this] { editCue(selectedId(m_lipTable)); });
    button(
        actions, tr("Bake to Timeline"), this,
        [this]
        {
            auto c = findItem(m_project.items("clips"), selectedId(m_lipTable));
            if (c.isEmpty())
                return;
            if (c.value("cues").toArray().isEmpty() && c.value("overrides").toArray().isEmpty())
            {
                showError(tr("Generate or edit mouth cues first."));
                return;
            }
            c["show_mouth_cues"] = true;
            m_project.updateClip(c, tr("Bake mouth cue lane"));
            m_navigation->setCurrentRow(1);
            seek(c.value("start_frame").toInt());
        },
        true);
    connect(m_lipCharacters, &QListWidget::itemClicked, this, [this] { refreshLipDetails(); });
    connect(m_lipTable, &QTableWidget::cellClicked, this,
            [this]
            {
                auto c = findItem(m_project.items("clips"), selectedId(m_lipTable));
                auto t = findItem(m_project.items("tracks"), c.value("track_id").toString());
                for (int i = 0; i < m_lipCharacters->count(); ++i)
                    if (m_lipCharacters->item(i)->data(Qt::UserRole).toString() ==
                        t.value("speaker_id").toString())
                        m_lipCharacters->setCurrentRow(i);
                refreshLipDetails();
            });
    connect(m_lipMouthMap, &QListWidget::itemDoubleClicked, this,
            [this](QListWidgetItem *item)
            {
                if (!m_lipCharacters->currentItem())
                    return;
                auto rig = findItem(m_project.items("characters"),
                                    m_lipCharacters->currentItem()->data(Qt::UserRole).toString());
                auto id = chooseAsset("image", tr("Assign mouth texture"));
                if (id.isEmpty())
                    return;
                auto map = rig.value("mouths").toObject();
                map[item->data(Qt::UserRole).toString()] = id;
                rig["mouths"] = map;
                m_project.setItems("characters", replace(m_project.items("characters"), rig),
                                   tr("Map mouth shape"));
            });
    return w;
}
void MainWindow::refreshLipDetails()
{
    if (!m_lipCharacters || !m_lipMouthMap)
        return;
    auto *item = m_lipCharacters->currentItem();
    auto rig =
        item ? findItem(m_project.items("characters"), item->data(Qt::UserRole).toString()) : QJsonObject{};
    m_lipMouthMap->clear();
    if (!rig.isEmpty())
    {
        if (m_lipLayers)
        {
            QSignalBlocker b(m_lipLayers);
            auto *root = m_lipLayers->topLevelItem(0);
            for (int i = 0; i < root->childCount(); ++i)
            {
                auto *item = root->child(i);
                item->setCheckState(0, rig.value("layer_visibility")
                                               .toObject()
                                               .value(item->data(0, Qt::UserRole).toString())
                                               .toBool(true)
                                           ? Qt::Checked
                                           : Qt::Unchecked);
            }
        }
        const QStringList shapes{"A / MBP", "B / etc.", "C / E", "D / AI",  "E / O",
                                 "F / U",   "G / FV",   "H / L", "X / rest"};
        for (const auto &shape : shapes)
        {
            const auto code = shape.left(1);
            const auto asset = rig.value("mouths").toObject().value(code).toString();
            auto *mouth =
                new QListWidgetItem(shape + (asset.isEmpty() ? tr(" · Unmapped") : QString{}), m_lipMouthMap);
            mouth->setData(Qt::UserRole, code);
            setCardIcon(m_lipMouthMap, mouth, m_project.assetPath(asset), "image");
        }
        auto ref = rig.value("reference").toString();
        if (ref.isEmpty())
            ref = rig.value("head").toString(rig.value("body").toString());
        Q_UNUSED(ref);
        renderLipPreview();
        m_lipX->setValue(0.5 + rig.value("mouth_x").toDouble() / qMax(1, m_project.size().width()));
        m_lipY->setValue(0.5 + rig.value("mouth_y").toDouble() / qMax(1, m_project.size().height()));
        m_lipScale->setValue(rig.value("mouth_scale").toDouble(0.15));
    }
    auto c = findItem(m_project.items("clips"), selectedId(m_lipTable));
    m_cueStrip->setClip(c, m_project.fps());
    m_cueStrip->setFrame(m_frame);
    if (!c.isEmpty())
        previewMedia(this, m_lipWaveform, m_project.assetPath(c.value("asset_id").toString()), "audio");
}
void MainWindow::renderLipPreview()
{
    if (!m_lipCharacters || !m_lipCharacters->currentItem() || m_navigation->currentRow() != 8)
        return;
    if (m_lipPreviewWatcher.isRunning())
    {
        m_lipPending = true;
        return;
    }
    const auto id = m_lipCharacters->currentItem()->data(Qt::UserRole).toString();
    auto rig = findItem(m_project.items("characters"), id);
    if (rig.isEmpty())
        return;
    const auto directory = m_project.directory(), scene = m_project.sceneId();
    auto data = m_project.data();
    const int frame = m_frame;
    QJsonArray tracks, clips;
    for (const auto &v : m_project.items("tracks"))
    {
        const auto t = v.toObject();
        if (t.value("scene_id").toString() == scene && t.value("kind") == "dialogue")
            tracks.append(t);
    }
    for (const auto &v : m_project.items("clips"))
    {
        auto c = v.toObject();
        if (c.value("scene_id").toString() == scene && c.value("track_id").toString() != "__rig_preview" &&
            findItem(tracks, c.value("track_id").toString()).value("kind") == "dialogue")
            clips.append(c);
    }
    const QString trackId = "__rig_preview";
    tracks.append(
        QJsonObject{{"id", trackId}, {"scene_id", scene}, {"kind", "character"}, {"visible", true}});
    QJsonObject actor{{"id", "preview"},     {"scene_id", scene},
                      {"track_id", trackId}, {"rig_id", id},
                      {"start_frame", 0},    {"duration_frames", qMax(1, m_project.duration())}};
    if (rig.value("head").toString().isEmpty() && rig.value("body").toString().isEmpty())
    {
        actor.remove("rig_id");
        actor["asset_id"] = rig.value("reference").toString();
    }
    clips.append(actor);
    data["tracks"] = tracks;
    data["clips"] = clips;
    auto settings = m_project.scene();
    settings.remove("camera");
    data["scenes"] = QJsonArray{settings};
    const auto size = m_project.size().scaled({640, 360}, Qt::KeepAspectRatio);
    const auto canvas = m_project.size();
    m_lipPreviewWatcher.setFuture(QtConcurrent::run(
        [this, data, directory, scene, frame, size, rig, canvas]
        {
            auto image = m_lipRenderer.frame(data, directory, scene, frame, size);
            QPainter p(&image);
            p.setRenderHint(QPainter::Antialiasing);
            const auto x =
                size.width() / 2.0 + (rig.value("head_x").toDouble() + rig.value("mouth_x").toDouble()) *
                                         size.width() / qMax(1, canvas.width());
            const auto y =
                size.height() / 2.0 + (rig.value("head_y").toDouble() + rig.value("mouth_y").toDouble()) *
                                          size.height() / qMax(1, canvas.height());
            p.setPen(QPen(QColor("#6ce6df"), 1.5));
            p.drawLine(QPointF(x - 9, y), QPointF(x + 9, y));
            p.drawLine(QPointF(x, y - 9), QPointF(x, y + 9));
            return image;
        }));
}
void MainWindow::startLipAnalysis(const QString &clipId)
{
    auto c = findItem(m_project.items("clips"), clipId);
    if (c.isEmpty())
        return;
    const auto track = findItem(m_project.items("tracks"), c.value("track_id").toString());
    const auto rig = findItem(m_project.items("characters"), track.value("speaker_id").toString());
    const auto mouths = rig.value("mouths").toObject();
    if (mouths.value("X").toString().isEmpty() || mouths.value("A").toString().isEmpty() ||
        mouths.value("D").toString().isEmpty())
    {
        showError(tr("Map rest (X), closed (A), and open (D) mouth images first."));
        return;
    }
    const auto engine = executable("rhubarb");
    if (engine.isEmpty())
    {
        showError(tr("Rhubarb missing. Configure the executable or use manual cues."));
        return;
    }
    const auto source = m_project.assetPath(c.value("asset_id").toString());
    auto destination = QDir(m_project.directory()).filePath("audio/.lip-" + uid());
    QDir().mkpath(destination);
    const auto wave = QDir(destination).filePath("voice.wav"),
               output = QDir(destination).filePath("cues.json");
    JobRequest prepare;
    prepare.name = tr("Prepare analyzer WAV");
    prepare.program = executable("ffmpeg");
    prepare.arguments = {"-y", "-i", source, "-vn", "-ar", "16000", "-ac", "1", "-c:a", "pcm_s16le", wave};
    prepare.output = wave;
    const bool mergeShort = m_lipMerge && m_lipMerge->isChecked(),
               holdLast = m_lipHold && m_lipHold->isChecked();
    prepare.success = [this, engine, output, clipId, mergeShort, holdLast](const QString &wave)
    {
        JobRequest lip;
        lip.name = tr("Analyze lip timing");
        lip.program = engine;
        lip.arguments = {"-r", "phonetic", "-f", "json", "-o", output, wave};
        lip.output = output;
        lip.verify = [](const QString &file)
        {
            QFile f(file);
            if (!f.open(QIODevice::ReadOnly))
                return f.errorString();
            return QJsonDocument::fromJson(f.readAll()).object().contains("mouthCues")
                       ? QString{}
                       : QObject::tr("Invalid Rhubarb JSON.");
        };
        lip.success = [this, clipId, mergeShort, holdLast](const QString &path)
        {
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly))
                return;
            auto c = findItem(m_project.items("clips"), clipId);
            if (c.isEmpty())
                return;
            QJsonArray cues;
            for (const auto &v : QJsonDocument::fromJson(f.readAll()).object().value("mouthCues").toArray())
            {
                auto o = v.toObject();
                int start = qCeil(o.value("start").toDouble() * m_project.fps()),
                    end = qCeil(o.value("end").toDouble() * m_project.fps());
                if (end > start)
                    cues.append(QJsonObject{{"start", start}, {"end", end}, {"mouth", o.value("value")}});
            }
            if (mergeShort)
            {
                QJsonArray merged;
                const int minimum = qMax(1, qCeil(m_project.fps() * 0.08));
                for (const auto &v : cues)
                {
                    auto cue = v.toObject();
                    if (!merged.isEmpty() && cue.value("end").toInt() - cue.value("start").toInt() < minimum)
                    {
                        auto prev = merged.last().toObject();
                        prev["end"] = cue.value("end");
                        merged[merged.size() - 1] = prev;
                    }
                    else
                        merged.append(cue);
                }
                cues = merged;
            }
            if (holdLast && !cues.isEmpty())
            {
                auto last = cues.last().toObject();
                last["end"] = qMax(last.value("end").toInt(),
                                   c.value("source_in_frame").toInt() + c.value("duration_frames").toInt());
                cues[cues.size() - 1] = last;
            }
            c["cues"] = cues;
            m_project.updateClip(c, tr("Analyze mouth cues"));
        };
        m_jobs.enqueue(lip);
    };
    m_jobs.enqueue(prepare);
}
void MainWindow::editCue(const QString &id)
{
    auto c = findItem(m_project.items("clips"), id);
    if (c.isEmpty())
        return;
    bool ok = false;
    const int max = c.value("source_in_frame").toInt() + c.value("duration_frames").toInt();
    int start = QInputDialog::getInt(
        this, tr("Cue"), tr("Source start frame"),
        qBound(0, m_frame - c.value("start_frame").toInt() + c.value("source_in_frame").toInt(),
               qMax(0, max - 1)),
        0, qMax(0, max - 1), 1, &ok);
    if (!ok)
        return;
    int end = QInputDialog::getInt(this, tr("Cue"), tr("Source end frame (exclusive)"), qMin(max, start + 3),
                                   start + 1, qMax(start + 1, max), 1, &ok);
    if (!ok)
        return;
    auto mouth = QInputDialog::getItem(this, tr("Mouth"), tr("Shape"),
                                       {"X", "A", "B", "C", "D", "E", "F", "G", "H"}, 0, false, &ok);
    if (!ok)
        return;
    auto overrides = c.value("overrides").toArray();
    overrides.prepend(QJsonObject{{"start", start}, {"end", end}, {"mouth", mouth}});
    c["overrides"] = overrides;
    m_project.updateClip(c, tr("Manual mouth cue"));
}
} // namespace Studio
