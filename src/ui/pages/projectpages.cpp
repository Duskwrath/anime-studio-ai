#include "pagehelpers.h"
#include <QTemporaryDir>
namespace Studio
{
QWidget *MainWindow::dashboard()
{
    QVBoxLayout *layout;
    auto *w =
        page(tr("Welcome to Anime Studio AI"),
             tr("AI-assisted anime production: from script to scenes, images, video, audio, and lip sync."),
             &layout);
    auto *columns = new QHBoxLayout;
    layout->addLayout(columns, 1);
    columns->setSpacing(14);
    auto *left = new QVBoxLayout;
    columns->addLayout(left, 3);
    auto *actions = row(left);
    auto *create = button(actions, tr("New Project"), this, [this] { newProject(); }, true);
    create->setMinimumHeight(46);
    auto *open = button(actions, tr("Open Project…"), this, [this] { openProject(); });
    open->setMinimumHeight(46);
    auto *recent = card(left, tr("Recent Projects"), 1);
    m_recentProjects = new QListWidget;
    m_recentProjects->setIconSize({135, 76});
    m_recentProjects->setSpacing(4);
    m_recentProjects->setWordWrap(true);
    recent->addWidget(m_recentProjects, 1);
    connect(m_recentProjects, &QListWidget::itemDoubleClicked, this,
            [this](QListWidgetItem *item) { openRecent(item->data(Qt::UserRole).toString()); });
    button(recent, tr("Open selected project"), this,
           [this]
           {
               if (auto *item = m_recentProjects->currentItem())
                   openRecent(item->data(Qt::UserRole).toString());
           });
    auto *right = new QVBoxLayout;
    columns->addLayout(right, 2);
    auto *hardware = card(right, tr("Hardware Status"), 3);
    m_hardwareStatus = new QLabel;
    m_hardwareStatus->setWordWrap(true);
    m_hardwareStatus->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_hardwareStatus->setTextFormat(Qt::RichText);
    hardware->addWidget(m_hardwareStatus, 1);
    button(hardware, tr("Refresh hardware"), this, [this] { refreshHardware(); });
    auto *offline = card(right, tr("Offline Readiness"), 2);
    auto *state = new QLabel(executable("ffmpeg").isEmpty() ? tr("FFmpeg setup required")
                                                            : tr("✓  Core editor ready for offline use"));
    state->setObjectName(executable("ffmpeg").isEmpty() ? "muted" : "success");
    state->setWordWrap(true);
    offline->addWidget(state);
    auto *desc = new QLabel(tr("Create, import, edit and export projects locally. Optional AI capabilities "
                               "require installed engines and compatible models."));
    desc->setWordWrap(true);
    desc->setObjectName("muted");
    offline->addWidget(desc);
    offline->addStretch();
    button(offline, tr("Model Manager"), this, [this] { m_navigation->setCurrentRow(10); });
    refreshHardware();
    refreshRecent();
    return w;
}
void MainWindow::rememberProject(const QString &path)
{
    if (path.isEmpty())
        return;
    QSettings s;
    auto list = s.value("recentProjects").toStringList();
    list.removeAll(path);
    list.prepend(path);
    while (list.size() > 12)
        list.removeLast();
    s.setValue("recent", path);
    s.setValue("recentProjects", list);
    refreshRecent();
}
void MainWindow::openRecent(const QString &path)
{
    if (path.isEmpty() || !maySwitch())
        return;
    QString error;
    if (!m_project.open(path, &error))
    {
        showError(error);
        return;
    }
    rememberProject(path);
    seek(0);
    m_navigation->setCurrentRow(1);
}
void MainWindow::refreshRecent()
{
    if (!m_recentProjects)
        return;
    m_recentProjects->clear();
    QSettings settings;
    auto paths = settings.value("recentProjects").toStringList();
    const auto previous = settings.value("recent").toString();
    if (!previous.isEmpty() && !paths.contains(previous))
        paths.prepend(previous);
    for (const auto &path : paths)
    {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly))
            continue;
        const auto data = QJsonDocument::fromJson(f.readAll()).object();
        auto canvas = data.value("canvas").toObject();
        auto *item = new QListWidgetItem(QString("%1\n%2\n%3 × %4   ·   %5 FPS")
                                             .arg(data.value("title").toString(tr("Untitled")),
                                                  QDir::toNativeSeparators(QFileInfo(path).absolutePath()))
                                             .arg(canvas.value("width").toInt())
                                             .arg(canvas.value("height").toInt())
                                             .arg(canvas.value("fps_num").toInt()),
                                         m_recentProjects);
        item->setData(Qt::UserRole, path);
        item->setSizeHint({200, 90});
        QString mediaPath;
        for (const auto &v : data.value("assets").toArray())
        {
            auto asset = v.toObject();
            if (asset.value("kind") == "image")
            {
                mediaPath = Project::resolve(QFileInfo(path).absolutePath(), asset);
                break;
            }
        }
        setCardIcon(m_recentProjects, item, mediaPath, "image");
    }
    if (m_recentProjects->count() == 0)
    {
        auto *empty = new QListWidgetItem(
            tr("No recent projects. Create a project or open an existing animation."), m_recentProjects);
        empty->setFlags(Qt::NoItemFlags);
        empty->setSizeHint({180, 88});
    }
}
void MainWindow::refreshHardware()
{
    if (!m_hardwareStatus)
        return;
    auto *work = new QFutureWatcher<QJsonObject>(this);
    connect(
        work, &QFutureWatcher<QJsonObject>::finished, this,
        [this, work]
        {
            const auto h = work->result();
            work->deleteLater();
            m_hardwareStatus->setText(
                QString("<b>GPU</b><br>%1<br><br><b>CPU</b><br>%2 · %3 threads<br><br><b>RAM</b>  %4 "
                        "GiB<br><span style='color:#b5b8c4'>%5 GiB available</span><br><br><b>Storage</b>  "
                        "%6 GiB free<br><br><b>Vulkan</b>  %7")
                    .arg(h.value("gpu").toString().toHtmlEscaped(), h.value("cpu").toString().toHtmlEscaped())
                    .arg(h.value("threads").toInt())
                    .arg(h.value("ram_total").toDouble(), 0, 'f', 1)
                    .arg(h.value("ram_available").toDouble(), 0, 'f', 1)
                    .arg(h.value("disk_free").toDouble(), 0, 'f', 1)
                    .arg(h.value("vulkan").toString()));
        });
    work->setFuture(QtConcurrent::run([] { return hardwareReport(); }));
}
QWidget *MainWindow::scenes()
{
    QVBoxLayout *l;
    auto *w = page(tr("Scenes"), {}, &l);
    w->setObjectName("panel");
    auto *buttons = row(l);
    button(
        buttons, tr("New"), this,
        [this]
        {
            if (!m_project.isOpen())
                return;
            bool ok = false;
            auto name =
                QInputDialog::getText(this, tr("Scene"), tr("Name"), QLineEdit::Normal, "New scene", &ok);
            if (ok && !name.isEmpty())
            {
                int seconds =
                    QInputDialog::getInt(this, tr("Scene"), tr("Duration seconds"), 15, 1, 3600, 1, &ok);
                if (ok)
                    m_project.addScene(name, seconds);
            }
        },
        true);
    button(buttons, tr("Open"), this, [this] { m_project.selectScene(selectedId(m_scenesTable)); });
    button(buttons, tr("Duplicate"), this,
           [this]
           {
               auto old = findItem(m_project.items("scenes"), selectedId(m_scenesTable));
               if (old.isEmpty())
                   return;
               auto next = m_project.data();
               auto s = m_project.items("scenes"), tracks = m_project.items("tracks"),
                    clips = m_project.items("clips");
               const auto original = old.value("id").toString(), id = uid();
               old["id"] = id;
               old["name"] = old.value("name").toString() + " copy";
               s.append(old);
               QHash<QString, QString> mapping;
               for (const auto &v : m_project.items("tracks"))
               {
                   auto t = v.toObject();
                   if (t.value("scene_id").toString() != original)
                       continue;
                   const auto tid = uid();
                   mapping[t.value("id").toString()] = tid;
                   t["id"] = tid;
                   t["scene_id"] = id;
                   tracks.append(t);
               }
               QHash<QString, QString> clipMapping;
               for (const auto &v : m_project.items("clips"))
               {
                   auto c = v.toObject();
                   if (c.value("scene_id").toString() != original)
                       continue;
                   auto copied = uid();
                   clipMapping[c.value("id").toString()] = copied;
                   c["id"] = copied;
                   c["scene_id"] = id;
                   c["track_id"] = mapping.value(c.value("track_id").toString());
                   clips.append(c);
               }
               next["scenes"] = s;
               next["tracks"] = tracks;
               next["clips"] = clips;
               auto dialogue = m_project.items("dialogue");
               for (const auto &v : m_project.items("dialogue"))
               {
                   auto line = v.toObject();
                   if (line.value("scene_id").toString() != original)
                       continue;
                   line["id"] = uid();
                   line["scene_id"] = id;
                   line["clip_id"] = clipMapping.value(line.value("clip_id").toString());
                   dialogue.append(line);
               }
               next["dialogue"] = dialogue;
               m_project.commit(next, tr("Duplicate scene"));
               m_project.selectScene(id);
           });
    m_scenesTable = table(l, {tr("Scene / Duration")});
    m_scenesTable->setIconSize(QSize(72, 45));
    m_scenesTable->verticalHeader()->setDefaultSectionSize(62);
    m_scenesTable->horizontalHeader()->hide();
    connect(m_scenesTable, &QTableWidget::cellClicked, this,
            [this] { m_project.selectScene(selectedId(m_scenesTable)); });
    auto *r = row(l);
    button(r, tr("Edit"), this,
           [this]
           {
               auto s = findItem(m_project.items("scenes"), selectedId(m_scenesTable));
               if (s.isEmpty())
                   return;
               bool ok = false;
               auto name = QInputDialog::getText(this, tr("Scene"), tr("Name"), QLineEdit::Normal,
                                                 s.value("name").toString(), &ok);
               if (!ok)
                   return;
               s["name"] = name;
               s["description"] = QInputDialog::getMultiLineText(this, tr("Scene"), tr("Shot description"),
                                                                 s.value("description").toString());
               m_project.setItems("scenes", replace(m_project.items("scenes"), s), tr("Edit scene"));
           });
    button(r, tr("Up"), this,
           [this]
           {
               auto a = m_project.items("scenes");
               for (qsizetype i = 1; i < a.size(); ++i)
                   if (a[i].toObject().value("id").toString() == selectedId(m_scenesTable))
                   {
                       auto v = a[i];
                       a[i] = a[i - 1];
                       a[i - 1] = v;
                       m_project.setItems("scenes", a, tr("Reorder scenes"));
                       break;
                   }
           });
    button(r, tr("Delete"), this,
           [this]
           {
               const auto id = selectedId(m_scenesTable);
               if (id.isEmpty() || m_project.items("scenes").size() <= 1)
                   return;
               auto next = m_project.data();
               next["scenes"] = erase(m_project.items("scenes"), id);
               for (const auto &key : {"tracks", "clips", "dialogue"})
               {
                   QJsonArray a;
                   for (const auto &v : m_project.items(key))
                       if (v.toObject().value("scene_id").toString() != id)
                           a.append(v);
                   next[key] = a;
               }
               m_project.commit(next, tr("Delete scene"));
           });
    button(l, tr("Camera keyframe"), this,
           [this]
           {
               auto s = m_project.scene();
               if (s.isEmpty())
                   return;
               bool ok = false;
               double x = QInputDialog::getDouble(this, tr("Camera"), tr("X"), 0, -10000, 10000, 2, &ok);
               if (!ok)
                   return;
               double y = QInputDialog::getDouble(this, tr("Camera"), tr("Y"), 0, -10000, 10000, 2, &ok);
               if (!ok)
                   return;
               double scale = QInputDialog::getDouble(this, tr("Camera"), tr("Zoom"), 1, 0.1, 10, 2, &ok);
               if (!ok)
                   return;
               auto camera = s.value("camera").toObject();
               auto keys = camera.value("keyframes").toArray();
               keys.append(QJsonObject{{"frame", m_frame}, {"x", x}, {"y", y}, {"scale", scale}});
               camera["keyframes"] = keys;
               s["camera"] = camera;
               m_project.setItems("scenes", replace(m_project.items("scenes"), s), tr("Camera keyframe"));
           });
    for (int i = 0; i < buttons->count(); ++i)
        if (auto *control = qobject_cast<QPushButton *>(buttons->itemAt(i)->widget()))
        {
            control->setToolTip(control->text());
            control->setAccessibleName(control->text());
            control->setText({});
            control->setFixedWidth(44);
        }
    buttons->addStretch();
    return w;
}
QWidget *MainWindow::assets()
{
    QVBoxLayout *l;
    auto *w = page(tr("Assets Library"), tr("Manage images, videos, audio, and other project assets."), &l);
    auto *tool = row(l);
    m_search = new QLineEdit;
    m_search->setPlaceholderText(tr("Search assets…"));
    m_search->addAction(studioIcon("search"), QLineEdit::LeadingPosition);
    tool->addWidget(m_search, 2);
    m_assetType = new QComboBox;
    m_assetType->addItems({tr("All assets"), tr("Images"), tr("Video"), tr("Audio")});
    tool->addWidget(m_assetType);
    button(tool, tr("Import Assets…"), this, [this] { importAssets(); }, true);
    button(tool, tr("Link external"), this,
           [this]
           {
               if (!m_project.isOpen())
                   return;
               auto p = QFileDialog::getOpenFileName(this, tr("Link external media"));
               if (!p.isEmpty())
                   importFile(p, true);
           });
    auto *view = new QToolButton;
    view->setIcon(studioIcon("grid"));
    view->setText(tr("Grid / list"));
    view->setToolTip(tr("Switch grid and list"));
    view->setCheckable(true);
    view->setChecked(true);
    tool->addWidget(view);
    auto *columns = new QHBoxLayout;
    l->addLayout(columns, 1);
    auto *left = new QVBoxLayout;
    columns->addLayout(left, 4);
    auto *stack = new QStackedWidget;
    left->addWidget(stack, 1);
    m_assetCards = new QListWidget;
    m_assetCards->setObjectName("assetCards");
    configureCards(m_assetCards, {190, 115}, {213, 172});
    stack->addWidget(m_assetCards);
    auto *tablePage = new QWidget;
    auto *tableLayout = new QVBoxLayout(tablePage);
    tableLayout->setContentsMargins(0, 0, 0, 0);
    m_assetsTable = table(tableLayout, {tr("Name"), tr("Type"), tr("Status")});
    stack->addWidget(tablePage);
    connect(view, &QToolButton::toggled, stack, [stack](bool grid) { stack->setCurrentIndex(grid ? 0 : 1); });
    auto *right = card(columns, tr("Asset Inspector"), 2);
    m_assetPreview = previewLabel(tr("Select media to preview"), 170);
    m_assetPreview->setMaximumHeight(255);
    right->addWidget(m_assetPreview);
    m_assetDetails = new QLabel(tr("No asset selected"));
    m_assetDetails->setWordWrap(true);
    m_assetDetails->setTextInteractionFlags(Qt::TextSelectableByMouse);
    right->addWidget(m_assetDetails);
    right->addStretch();
    auto select = [this](const QString &id)
    {
        m_assetSelection = id;
        auto a = findItem(m_project.items("assets"), id);
        if (a.isEmpty())
            return;
        const auto path = m_project.assetPath(id);
        previewMedia(this, m_assetPreview, path, a.value("kind").toString());
        m_assetDetails->setText(
            QString("<b>%1</b><br><br>Type: %2<br>Size: %3 MB<br>Resolution: %4 × %5<br>Duration: "
                    "%6<br>Imported: %7<br><br>Path: %8<br><br>Tags: %9<br>License: %10")
                .arg(a.value("name").toString().toHtmlEscaped(), a.value("kind").toString())
                .arg(a.value("bytes").toDouble() / 1048576, 0, 'f', 2)
                .arg(a.value("width").toInt())
                .arg(a.value("height").toInt())
                .arg(durationText(a.value("duration").toDouble()), a.value("created").toString(),
                     path.toHtmlEscaped(), a.value("tags").toString().toHtmlEscaped(),
                     a.value("license").toString().toHtmlEscaped()));
    };
    connect(m_assetCards, &QListWidget::currentItemChanged, this,
            [select](QListWidgetItem *item)
            {
                if (item)
                    select(item->data(Qt::UserRole).toString());
            });
    connect(m_assetsTable, &QTableWidget::cellClicked, this,
            [this, select] { select(selectedId(m_assetsTable)); });
    connect(m_assetCards, &QListWidget::itemDoubleClicked, this,
            [this](QListWidgetItem *item)
            {
                auto path = m_project.assetPath(item->data(Qt::UserRole).toString());
                if (QFileInfo::exists(path))
                    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
            });
    connect(m_search, &QLineEdit::textChanged, this, [this] { refreshAssetCards(); });
    connect(m_assetType, &QComboBox::currentIndexChanged, this, [this] { refreshAssetCards(); });
    button(
        right, tr("Add to Scene"), this,
        [this]
        {
            addToTimeline(m_assetSelection);
            m_navigation->setCurrentRow(1);
        },
        true);
    button(right, tr("Relink"), this,
           [this]
           {
               auto a = findItem(m_project.items("assets"), m_assetSelection);
               if (a.isEmpty())
                   return;
               auto file = QFileDialog::getOpenFileName(this, tr("Locate media"));
               if (file.isEmpty())
                   return;
               QString error;
               auto metadata = probeMedia(file, &error);
               if (metadata.isEmpty() || metadata.value("kind") != a.value("kind"))
               {
                   showError(error.isEmpty() ? tr("Select the same media type.") : error);
                   return;
               }
               a["path"] = file;
               for (auto it = metadata.begin(); it != metadata.end(); ++it)
                   a[it.key()] = it.value();
               updateAsset(a);
           });
    button(right, tr("Tags / attribution"), this,
           [this]
           {
               auto a = findItem(m_project.items("assets"), m_assetSelection);
               if (a.isEmpty())
                   return;
               QDialog d(this);
               d.setWindowTitle(tr("Asset attribution"));
               QFormLayout form(&d);
               QLineEdit tags(a.value("tags").toString()), license(a.value("license").toString());
               form.addRow(tr("Tags"), &tags);
               form.addRow(tr("Source / license"), &license);
               QDialogButtonBox box(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
               form.addRow(&box);
               connect(&box, &QDialogButtonBox::accepted, &d, &QDialog::accept);
               connect(&box, &QDialogButtonBox::rejected, &d, &QDialog::reject);
               if (d.exec() == QDialog::Accepted)
               {
                   a["tags"] = tags.text();
                   a["license"] = license.text();
                   updateAsset(a);
               }
           });
    auto *find = new QShortcut(QKeySequence::Find, w);
    connect(find, &QShortcut::activated, m_search, qOverload<>(&QWidget::setFocus));
    return w;
}
void MainWindow::refreshAssetCards()
{
    if (!m_assetCards)
        return;
    QSignalBlocker block(m_assetCards);
    m_assetCards->clear();
    QList<QStringList> rows;
    QStringList ids;
    const QString type = QStringList{"", "image", "video", "audio"}.value(m_assetType->currentIndex());
    for (const auto &v : m_project.items("assets"))
    {
        auto a = v.toObject();
        auto id = a.value("id").toString();
        auto name = a.value("name").toString();
        auto kind = a.value("kind").toString();
        if (!type.isEmpty() && type != kind)
            continue;
        if (!(name + " " + a.value("tags").toString() + " " + kind)
                 .contains(m_search->text(), Qt::CaseInsensitive))
            continue;
        auto *item = new QListWidgetItem(QString("%1\n%2  •  %3 MB")
                                             .arg(name, kind.toUpper())
                                             .arg(a.value("bytes").toDouble() / 1048576., 0, 'f', 1),
                                         m_assetCards);
        item->setData(Qt::UserRole, id);
        item->setToolTip(name);
        setCardIcon(m_assetCards, item, m_project.assetPath(id), kind);
        if (id == m_assetSelection)
            m_assetCards->setCurrentItem(item);
        ids << id;
        rows << QStringList{name, kind,
                            QFileInfo::exists(m_project.assetPath(id)) ? tr("Ready") : tr("Missing")};
    }
    fillTable(m_assetsTable, rows, ids);
    block.unblock();
    if (m_assetCards->count() && m_assetCards->currentRow() < 0)
        m_assetCards->setCurrentRow(0);
    else if (!m_assetCards->count())
    {
        m_assetSelection.clear();
        m_assetPreview->setText(tr("Select media to preview"));
        m_assetDetails->setText(tr("No asset selected"));
    }
}
QWidget *MainWindow::characters()
{
    QVBoxLayout *l;
    auto *w = page(tr("Character Library"), {}, &l);
    auto *tools = row(l);
    button(tools, tr("New Character"), this, [this] { editCharacter({}); }, true);
    button(tools, tr("Duplicate"), this,
           [this]
           {
               auto rig = findItem(m_project.items("characters"), selectedId(m_charactersTable));
               if (rig.isEmpty())
                   return;
               rig["id"] = uid();
               rig["name"] = rig.value("name").toString() + tr(" copy");
               m_project.setItems("characters", replace(m_project.items("characters"), rig),
                                  tr("Duplicate rig"));
           });
    button(tools, tr("Import"), this, [this] { importRig(); });
    button(tools, tr("Export"), this, [this] { exportRig(selectedId(m_charactersTable)); });
    tools->addStretch();
    m_characterSearch = new QLineEdit;
    m_characterSearch->setPlaceholderText(tr("Search characters…"));
    tools->addWidget(m_characterSearch);
    connect(m_characterSearch, &QLineEdit::textChanged, this, [this] { refreshPage(); });
    auto *columns = new QHBoxLayout;
    l->addLayout(columns, 1);
    auto *list = card(columns, tr("Characters"), 2);
    m_charactersTable = table(list, {tr("Character")});
    m_charactersTable->setIconSize({65, 65});
    m_charactersTable->verticalHeader()->setDefaultSectionSize(75);
    m_charactersTable->horizontalHeader()->hide();
    auto *detail = new QVBoxLayout;
    columns->addLayout(detail, 5);
    auto *top = card(detail, {}, 3);
    auto *portraitRow = row(top);
    m_characterPreview = previewLabel(tr("Select a character"), 220);
    portraitRow->addWidget(m_characterPreview, 2);
    m_characterDetails = new QLabel(tr("Character profile"));
    m_characterDetails->setWordWrap(true);
    m_characterDetails->setTextFormat(Qt::RichText);
    m_characterDetails->setAlignment(Qt::AlignTop);
    portraitRow->addWidget(m_characterDetails, 3);
    auto *referenceRow = new QHBoxLayout;
    detail->addLayout(referenceRow, 2);
    auto *refs = card(referenceRow, tr("Reference images"), 3);
    m_characterRefs = new QListWidget;
    configureCards(m_characterRefs, {100, 70}, {120, 105});
    m_characterRefs->setMaximumHeight(135);
    refs->addWidget(m_characterRefs);
    auto *palettePanel = card(referenceRow, tr("Color Palette"), 1);
    m_paletteLabel = new QLabel(tr("No colors mapped"));
    m_paletteLabel->setTextFormat(Qt::RichText);
    m_paletteLabel->setWordWrap(true);
    palettePanel->addWidget(m_paletteLabel);
    palettePanel->addStretch();
    auto *actions = row(detail);
    button(actions, tr("Voice assignment and rig"), this,
           [this] { editCharacter(selectedId(m_charactersTable)); });
    button(
        actions, tr("Place in scene"), this,
        [this]
        {
            auto id = selectedId(m_charactersTable);
            if (!id.isEmpty())
            {
                addToTimeline({}, id);
                m_navigation->setCurrentRow(1);
            }
        },
        true);
    connect(m_charactersTable, &QTableWidget::cellClicked, this, [this] { refreshCharacterDetails(); });
    connect(m_charactersTable, &QTableWidget::cellDoubleClicked, this,
            [this] { editCharacter(selectedId(m_charactersTable)); });
    return w;
}
void MainWindow::refreshCharacterDetails()
{
    if (!m_characterDetails)
        return;
    auto rig = findItem(m_project.items("characters"), selectedId(m_charactersTable));
    if (rig.isEmpty())
        return;
    auto ref = rig.value("reference").toString(rig.value("head").toString());
    if (ref.isEmpty())
        ref = rig.value("body").toString();
    previewMedia(this, m_characterPreview, m_project.assetPath(ref), "image");
    m_characterRefs->clear();
    QStringList refs;
    for (auto v : rig.value("references").toArray())
        if (!v.toString().isEmpty())
            refs << v.toString();
    if (!ref.isEmpty() && !refs.contains(ref))
        refs.prepend(ref);
    for (const auto &id : refs)
    {
        auto a = findItem(m_project.items("assets"), id);
        auto *item = new QListWidgetItem(a.value("name").toString(), m_characterRefs);
        item->setData(Qt::UserRole, id);
        setCardIcon(m_characterRefs, item, m_project.assetPath(id), "image");
    }
    QString html;
    for (const auto &value :
         rig.value("palette").toString().split(QRegularExpression("[,;\\s]+"), Qt::SkipEmptyParts))
    {
        QColor color(value);
        if (color.isValid())
            html += QString("<span style='background-color:%1;color:%2;font-size:23px'>■</span> ")
                        .arg(color.name(), color.name());
    }
    m_paletteLabel->setText(html.isEmpty() ? tr("No colors mapped") : html);
    m_characterDetails->setText(QString("<h2>%1</h2><p>Full name: %2</p><p>Age: %3</p><p>Role: "
                                        "%4</p><p>%5</p><p>Voice: %6</p><p>Mapped mouths: %7 / 9</p>")
                                    .arg(rig.value("name").toString().toHtmlEscaped(),
                                         rig.value("full_name").toString().toHtmlEscaped())
                                    .arg(rig.value("age").toInt())
                                    .arg(rig.value("role").toString().toHtmlEscaped(),
                                         rig.value("description").toString().toHtmlEscaped(),
                                         rig.value("voice").toString().toHtmlEscaped())
                                    .arg(rig.value("mouths").toObject().size()));
}
void MainWindow::exportRig(const QString &id)
{
    const auto rig = findItem(m_project.items("characters"), id);
    if (rig.isEmpty())
        return;
    auto output = QFileDialog::getSaveFileName(this, tr("Export character package"),
                                               rig.value("name").toString() + ".asrig",
                                               tr("Anime Studio Rig (*.asrig)"));
    if (output.isEmpty())
        return;
    if (!output.endsWith(".asrig", Qt::CaseInsensitive))
        output += ".asrig";
    QSet<QString> ids;
    for (const auto &key : {"body", "head", "eyes_open", "eyes_closed", "reference"})
        ids.insert(rig.value(key).toString());
    for (auto value : rig.value("mouths").toObject())
        ids.insert(value.toString());
    for (auto value : rig.value("references").toArray())
        ids.insert(value.toString());
    ids.remove(QString{});
    QJsonArray assets;
    for (const auto &assetId : ids)
    {
        auto a = findItem(m_project.items("assets"), assetId);
        QFile file(m_project.assetPath(assetId));
        if (!file.open(QIODevice::ReadOnly) || file.size() > 64 * 1024 * 1024)
        {
            showError(
                tr("Cannot package rig asset %1 (maximum 64 MB per image).").arg(a.value("name").toString()));
            return;
        }
        a["data"] = QString::fromLatin1(file.readAll().toBase64());
        assets.append(a);
    }
    QString error;
    if (!Project::writeJson(
            output, {{"format", "anime-studio-rig"}, {"version", 1}, {"rig", rig}, {"assets", assets}},
            &error))
        showError(error);
    else
        statusBar()->showMessage(tr("Character package exported."), 5000);
}
void MainWindow::importRig()
{
    if (!m_project.isOpen())
    {
        showError(tr("Create or open a project first."));
        return;
    }
    const auto input = QFileDialog::getOpenFileName(this, tr("Import character package"), {},
                                                    tr("Anime Studio Rig (*.asrig)"));
    if (input.isEmpty())
        return;
    QFile file(input);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 256 * 1024 * 1024)
    {
        showError(tr("Cannot read character package."));
        return;
    }
    const auto package = QJsonDocument::fromJson(file.readAll()).object();
    auto rig = package.value("rig").toObject();
    if (package.value("format") != "anime-studio-rig" || package.value("version").toInt() != 1 ||
        rig.isEmpty())
    {
        showError(tr("Unsupported character package."));
        return;
    }
    QTemporaryDir temporary;
    QHash<QString, QString> remap;
    QJsonArray assets = m_project.items("assets");
    for (const auto &v : package.value("assets").toArray())
    {
        auto a = v.toObject();
        auto bytes = QByteArray::fromBase64(a.value("data").toString().toLatin1());
        if (bytes.isEmpty() || bytes.size() > 64 * 1024 * 1024 ||
            QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex()) !=
                a.value("sha256").toString())
        {
            showError(tr("Character package checksum failed."));
            return;
        }
        QFile local(
            QDir(temporary.path()).filePath(uid() + "_" + QFileInfo(a.value("name").toString()).fileName()));
        if (!local.open(QIODevice::WriteOnly) || local.write(bytes) != bytes.size())
        {
            showError(tr("Cannot unpack character asset."));
            return;
        }
        local.close();
        QString error;
        auto imported = importMedia(m_project.directory(), local.fileName(), false,
                                    {{"source", "character package"}}, &error);
        if (imported.isEmpty() || imported.value("kind") != "image")
        {
            showError(error.isEmpty() ? tr("Invalid rig image.") : error);
            return;
        }
        imported["name"] = a.value("name");
        imported["license"] = a.value("license");
        remap[a.value("id").toString()] = imported.value("id").toString();
        assets.append(imported);
    }
    for (const auto &key : {"body", "head", "eyes_open", "eyes_closed", "reference"})
        rig[key] = remap.value(rig.value(key).toString());
    auto mouths = rig.value("mouths").toObject();
    for (auto it = mouths.begin(); it != mouths.end(); ++it)
        it.value() = remap.value(it.value().toString());
    rig["mouths"] = mouths;
    QJsonArray refs;
    for (auto v : rig.value("references").toArray())
        if (remap.contains(v.toString()))
            refs.append(remap.value(v.toString()));
    rig["references"] = refs;
    rig["id"] = uid();
    auto next = m_project.data();
    next["assets"] = assets;
    next["characters"] = replace(m_project.items("characters"), rig);
    m_project.commit(next, tr("Import character package"));
}
void MainWindow::editCharacter(const QString &id)
{
    if (!m_project.isOpen())
        return;
    auto rig = findItem(m_project.items("characters"), id);
    if (rig.isEmpty())
        rig = {{"id", uid()}, {"name", "New character"}};
    QDialog d(this);
    d.setWindowTitle(tr("Character rig"));
    d.resize(500, 660);
    QVBoxLayout layout(&d);
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    auto *pane = new QWidget;
    auto *form = new QFormLayout(pane);
    scroll->setWidget(pane);
    layout.addWidget(scroll);
    QLineEdit name(rig.value("name").toString());
    form->addRow(tr("Name"), &name);
    QLineEdit fullName(rig.value("full_name").toString()), role(rig.value("role").toString()),
        voice(rig.value("voice").toString()), palette(rig.value("palette").toString());
    QSpinBox age;
    age.setRange(0, 150);
    age.setValue(rig.value("age").toInt());
    QPlainTextEdit description(rig.value("description").toString());
    description.setMaximumHeight(75);
    form->addRow(tr("Full name"), &fullName);
    form->addRow(tr("Age"), &age);
    form->addRow(tr("Role"), &role);
    form->addRow(tr("Description"), &description);
    form->addRow(tr("Voice / provider"), &voice);
    form->addRow(tr("Palette (hex colors)"), &palette);
    auto *references = new QListWidget;
    references->setSelectionMode(QAbstractItemView::MultiSelection);
    references->setMaximumHeight(100);
    QSet<QString> selectedRefs;
    for (auto v : rig.value("references").toArray())
        selectedRefs.insert(v.toString());
    for (auto v : m_project.items("assets"))
    {
        auto a = v.toObject();
        if (a.value("kind") != "image")
            continue;
        auto *item = new QListWidgetItem(a.value("name").toString(), references);
        item->setData(Qt::UserRole, a.value("id").toString());
        item->setSelected(selectedRefs.contains(a.value("id").toString()));
    }
    form->addRow(tr("Reference portraits"), references);
    QHash<QString, QComboBox *> combos;
    auto assetCombo = [&](QString key, QString label, QString current)
    {
        auto *box = new QComboBox;
        box->addItem(tr("Unmapped"), QString{});
        for (const auto &v : m_project.items("assets"))
        {
            auto a = v.toObject();
            if (a.value("kind") == "image")
                box->addItem(a.value("name").toString(), a.value("id").toString());
        }
        box->setCurrentIndex(qMax(0, box->findData(current)));
        form->addRow(label, box);
        combos[key] = box;
    };
    for (const auto &key : {"body", "head", "eyes_open", "eyes_closed", "reference"})
        assetCombo(key, key, rig.value(key).toString());
    auto mouths = rig.value("mouths").toObject();
    QHash<QString, QComboBox *> fallbackCombos;
    for (const auto &key : {"B", "C", "E", "F", "G", "H"})
    {
        auto *combo = new QComboBox;
        combo->addItems({"X", "A", "D"});
        combo->setCurrentText(rig.value("mouth_fallbacks").toObject().value(key).toString("X"));
        form->addRow(tr("Fallback %1").arg(key), combo);
        fallbackCombos[key] = combo;
    }
    for (const auto &key : {"A", "B", "C", "D", "E", "F", "G", "H", "X"})
        assetCombo(key, tr("Mouth %1").arg(key), mouths.value(key).toString());
    QHash<QString, QDoubleSpinBox *> numbers;
    for (auto key : {"head_x", "head_y", "mouth_x", "mouth_y", "mouth_scale", "blink_period", "blink_phase",
                     "breath_amplitude", "breath_period", "head_rotation", "head_scale"})
    {
        auto *spin = new QDoubleSpinBox;
        spin->setRange(QString(key) == "mouth_scale" || QString(key) == "head_scale" ? 0.01 : -10000, 10000);
        spin->setDecimals(3);
        spin->setValue(rig.value(key).toDouble(QString(key) == "mouth_scale"     ? 0.15
                                               : QString(key) == "blink_period"  ? 4
                                               : QString(key) == "head_scale"    ? 1
                                               : QString(key) == "breath_period" ? 3
                                                                                 : 0));
        form->addRow(key, spin);
        numbers[key] = spin;
    }
    QDialogButtonBox b(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout.addWidget(&b);
    connect(&b, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    connect(&b, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    if (d.exec() != QDialog::Accepted)
        return;
    if (name.text().trimmed().isEmpty())
    {
        showError(tr("Character name is required."));
        return;
    }
    rig["name"] = name.text();
    rig["full_name"] = fullName.text();
    rig["age"] = age.value();
    rig["role"] = role.text();
    rig["description"] = description.toPlainText();
    rig["voice"] = voice.text();
    rig["palette"] = palette.text();
    QJsonObject fallback;
    for (auto it = fallbackCombos.begin(); it != fallbackCombos.end(); ++it)
        fallback[it.key()] = it.value()->currentText();
    rig["mouth_fallbacks"] = fallback;
    for (auto it = combos.begin(); it != combos.end(); ++it)
    {
        if (it.key().size() == 1)
            mouths[it.key()] = it.value()->currentData().toString();
        else
            rig[it.key()] = it.value()->currentData().toString();
    }
    for (auto it = numbers.begin(); it != numbers.end(); ++it)
        rig[it.key()] = it.value()->value();
    rig["mouths"] = mouths;
    QJsonArray selectedReferences;
    for (auto *item : references->selectedItems())
        selectedReferences.append(item->data(Qt::UserRole).toString());
    rig["references"] = selectedReferences;
    m_project.setItems("characters", replace(m_project.items("characters"), rig), tr("Save character rig"));
}
QWidget *MainWindow::script()
{
    QVBoxLayout *l;
    auto *w =
        page(tr("Script Editor"), tr("Write multilingual dialogue and link recordings to speakers."), &l);
    auto editRow = [this](const QString &id)
    {
        if (!m_project.isOpen())
            return;
        auto line = findItem(m_project.items("dialogue"), id);
        if (line.isEmpty())
            line = {{"id", uid()}, {"scene_id", m_project.sceneId()}, {"locale", "my-MM"}};
        QDialog d(this);
        d.setWindowTitle(tr("Dialogue line"));
        d.resize(560, 390);
        QFormLayout form(&d);
        QComboBox speaker, language;
        for (auto v : m_project.items("characters"))
        {
            auto c = v.toObject();
            speaker.addItem(c.value("name").toString(), c.value("id").toString());
        }
        speaker.setCurrentIndex(qMax(0, speaker.findData(line.value("speaker_id").toString())));
        language.setEditable(true);
        language.addItems({"my-MM", "en-US", "ja-JP"});
        language.setCurrentText(line.value("locale").toString("my-MM"));
        QPlainTextEdit english(line.value("english").toString(
            line.value("locale") == "en-US" ? line.value("text").toString() : QString{})),
            burmese(line.value("burmese").toString(
                line.value("locale") != "en-US" ? line.value("text").toString() : QString{}));
        QLineEdit notes(line.value("notes").toString());
        form.addRow(tr("Speaker"), &speaker);
        form.addRow(tr("Language"), &language);
        form.addRow(tr("English dialogue"), &english);
        form.addRow(tr("Burmese dialogue"), &burmese);
        form.addRow(tr("Notes"), &notes);
        QDialogButtonBox box(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        form.addRow(&box);
        connect(&box, &QDialogButtonBox::accepted, &d, &QDialog::accept);
        connect(&box, &QDialogButtonBox::rejected, &d, &QDialog::reject);
        if (d.exec() != QDialog::Accepted)
            return;
        if (speaker.currentData().toString().isEmpty())
        {
            showError(tr("Create a character first."));
            return;
        }
        line["speaker_id"] = speaker.currentData().toString();
        line["english"] = english.toPlainText();
        line["burmese"] = burmese.toPlainText();
        line["locale"] = language.currentText();
        line["text"] =
            language.currentText().startsWith("my") ? burmese.toPlainText() : english.toPlainText();
        line["notes"] = notes.text();
        m_project.setItems("dialogue", replace(m_project.items("dialogue"), line), tr("Edit dialogue"));
    };
    auto *tools = row(l);
    button(tools, tr("New line"), this, [editRow] { editRow({}); }, true);
    button(tools, tr("Edit"), this, [this, editRow] { editRow(selectedId(m_scriptTable)); });
    button(tools, tr("Record…"), this, [this] { m_navigation->setCurrentRow(7); });
    button(tools, tr("Import audio…"), this, [this] { importAssets(); });
    button(tools, tr("Auto Link"), this,
           [this]
           {
               auto line = findItem(m_project.items("dialogue"), selectedId(m_scriptTable));
               if (line.isEmpty())
                   return;
               auto asset = chooseAsset("audio");
               if (asset.isEmpty())
                   return;
               line["audio_asset"] = asset;
               m_project.setItems("dialogue", replace(m_project.items("dialogue"), line),
                                  tr("Link recording"));
           });
    tools->addStretch();
    auto *columns = new QHBoxLayout;
    l->addLayout(columns, 1);
    auto *left = card(columns, tr("Scenes"), 1);
    m_scriptScenes = new QListWidget;
    m_scriptScenes->setWordWrap(true);
    left->addWidget(m_scriptScenes, 1);
    connect(m_scriptScenes, &QListWidget::itemClicked, this,
            [this](QListWidgetItem *item) { m_project.selectScene(item->data(Qt::UserRole).toString()); });
    auto *right = card(columns, tr("Dialogue"), 4);
    m_scriptTable = table(
        right, {tr("Speaker"), tr("Dialogue (English)"), tr("Dialogue (Burmese)"), tr("Audio (Linked)")});
    m_scriptTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_scriptTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_scriptTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_scriptTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_scriptTable->verticalHeader()->setDefaultSectionSize(52);
    connect(m_scriptTable, &QTableWidget::cellDoubleClicked, this,
            [this, editRow] { editRow(selectedId(m_scriptTable)); });
    auto *linked = card(l, tr("Linked Audio"));
    auto *wave = row(linked);
    auto *play = button(wave, tr("Play"), this,
                        [this]
                        {
                            auto line = findItem(m_project.items("dialogue"), selectedId(m_scriptTable));
                            auto path = m_project.assetPath(line.value("audio_asset").toString());
                            if (path.isEmpty())
                                return;
                            if (m_mediaPlayer->playbackState() == QMediaPlayer::PlayingState)
                                m_mediaPlayer->pause();
                            else
                            {
                                m_mediaPlayer->setSource(QUrl::fromLocalFile(path));
                                m_mediaPlayer->play();
                            }
                        });
    Q_UNUSED(play);
    m_scriptWaveform = previewLabel(tr("Select a linked voice line"), 72);
    m_scriptWaveform->setMaximumHeight(100);
    wave->addWidget(m_scriptWaveform, 1);
    connect(m_scriptTable, &QTableWidget::cellClicked, this,
            [this]
            {
                auto d = findItem(m_project.items("dialogue"), selectedId(m_scriptTable));
                previewMedia(this, m_scriptWaveform, m_project.assetPath(d.value("audio_asset").toString()),
                             "audio");
            });
    button(
        linked, tr("Place dialogue at playhead"), this,
        [this]
        {
            auto d = findItem(m_project.items("dialogue"), selectedId(m_scriptTable));
            const auto asset = d.value("audio_asset").toString(), speaker = d.value("speaker_id").toString();
            if (asset.isEmpty() || speaker.isEmpty())
            {
                showError(tr("Assign a recording and speaker first."));
                return;
            }
            QString track;
            for (const auto &v : m_project.items("tracks"))
            {
                auto t = v.toObject();
                if (t.value("scene_id").toString() == m_project.sceneId() &&
                    t.value("speaker_id").toString() == speaker && t.value("kind") == "dialogue" &&
                    !t.value("locked").toBool())
                {
                    track = t.value("id").toString();
                    break;
                }
            }
            if (track.isEmpty())
            {
                m_project.addTrack(findItem(m_project.items("characters"), speaker).value("name").toString() +
                                       " Voice",
                                   "dialogue", speaker);
                track = m_project.items("tracks").last().toObject().value("id").toString();
            }
            const auto a = findItem(m_project.items("assets"), asset);
            auto before = m_project.items("clips").size();
            m_project.addClip(track, asset, m_frame,
                              qMax(1, qRound(a.value("duration").toDouble() * m_project.fps())));
            if (m_project.items("clips").size() > before)
            {
                d["clip_id"] = m_project.items("clips").last().toObject().value("id").toString();
                m_project.setItems("dialogue", replace(m_project.items("dialogue"), d), tr("Place dialogue"));
                m_navigation->setCurrentRow(1);
            }
        },
        true);
    return w;
}
void MainWindow::refreshScenePicker()
{
    if (!m_scriptScenes)
        return;
    QSignalBlocker blocker(m_scriptScenes);
    m_scriptScenes->clear();
    for (const auto &v : m_project.items("scenes"))
    {
        auto s = v.toObject();
        const auto id = s.value("id").toString();
        auto *i = new QListWidgetItem(
            s.value("name").toString() + "\n" +
                durationText(double(s.value("duration_frames").toInt()) / m_project.fps()),
            m_scriptScenes);
        i->setData(Qt::UserRole, id);
        i->setSizeHint({120, 60});
        if (id == m_project.sceneId())
            m_scriptScenes->setCurrentItem(i);
    }
}
} // namespace Studio
