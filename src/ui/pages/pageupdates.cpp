#include "pagehelpers.h"
namespace Studio
{
void MainWindow::refreshPage()
{
    if (m_refreshing || !m_navigation)
        return;
    m_refreshing = true;
    const auto tab = m_navigation->currentRow();
    QList<QStringList> rows;
    QStringList ids;
    auto add = [&](const QJsonObject &object, QStringList row)
    {
        ids << object.value("id").toString();
        rows << row;
    };
    if (tab == 0)
        refreshRecent();
    else if (tab == 1)
    {
        int n = 0, total = 0;
        for (const auto &v : m_project.items("scenes"))
        {
            auto s = v.toObject();
            int frames = s.value("duration_frames").toInt();
            add(s, {QString("%1  %2\n%3 — %4")
                        .arg(++n, 2, 10, QChar('0'))
                        .arg(s.value("name").toString(),
                             durationText(double(total) / qMax(1, m_project.fps())).left(5),
                             durationText(double(total + frames) / qMax(1, m_project.fps())).left(5))});
            total += frames;
        }
        fillTable(m_scenesTable, rows, ids);
        for (int i = 0; i < ids.size(); ++i)
        {
            auto *item = m_scenesTable->item(i, 0);
            if (!item)
                continue;
            QIcon icon = studioIcon("scenes", QColor("#a58cf1"));
            for (const auto &v : m_project.items("clips"))
            {
                auto c = v.toObject();
                if (c.value("scene_id").toString() != ids[i])
                    continue;
                auto asset = findItem(m_project.items("assets"), c.value("asset_id").toString());
                if (asset.value("kind") != "image")
                    continue;
                QImageReader reader(m_project.assetPath(asset.value("id").toString()));
                reader.setScaledSize(reader.size().scaled({140, 90}, Qt::KeepAspectRatio));
                auto image = reader.read();
                if (!image.isNull())
                    icon = QIcon(QPixmap::fromImage(image));
                break;
            }
            item->setIcon(icon);
            if (ids[i] == m_project.sceneId())
                m_scenesTable->selectRow(i);
        }
    }
    else if (tab == 2)
    {
        for (const auto &v : m_project.items("characters"))
        {
            auto c = v.toObject();
            const auto name = c.value("name").toString();
            if (!name.contains(m_characterSearch->text(), Qt::CaseInsensitive))
                continue;
            add(c, {name + "\n" + c.value("role").toString(tr("Character"))});
        }
        fillTable(m_charactersTable, rows, ids);
        for (int i = 0; i < ids.size(); ++i)
        {
            auto c = findItem(m_project.items("characters"), ids[i]);
            auto ref = c.value("reference").toString();
            if (ref.isEmpty())
                ref = c.value("head").toString(c.value("body").toString());
            QImageReader reader(m_project.assetPath(ref));
            reader.setScaledSize(reader.size().scaled({100, 100}, Qt::KeepAspectRatio));
            auto image = reader.read();
            m_charactersTable->item(i, 0)->setIcon(image.isNull() ? studioIcon("user", QColor("#a58cf1"))
                                                                  : QIcon(QPixmap::fromImage(image)));
        }
        if (m_charactersTable->rowCount() && m_charactersTable->currentRow() < 0)
            m_charactersTable->selectRow(0);
        refreshCharacterDetails();
    }
    else if (tab == 3)
        refreshAssetCards();
    else if (tab == 4)
    {
        refreshScenePicker();
        for (const auto &v : m_project.items("dialogue"))
        {
            auto d = v.toObject();
            if (d.value("scene_id").toString() != m_project.sceneId())
                continue;
            auto c = findItem(m_project.items("characters"), d.value("speaker_id").toString());
            auto a = findItem(m_project.items("assets"), d.value("audio_asset").toString());
            add(d,
                {c.value("name").toString(),
                 d.value("english").toString(
                     d.value("locale").toString().startsWith("en") ? d.value("text").toString() : QString{}),
                 d.value("burmese").toString(
                     d.value("locale").toString().startsWith("my") ? d.value("text").toString() : QString{}),
                 a.isEmpty() ? tr("Missing")
                             : tr("✓ Linked (%1)").arg(durationText(a.value("duration").toDouble()))});
        }
        fillTable(m_scriptTable, rows, ids);
        if (m_scriptTable->rowCount() && m_scriptTable->currentRow() < 0)
            m_scriptTable->selectRow(0);
        auto line = findItem(m_project.items("dialogue"), selectedId(m_scriptTable));
        if (!line.isEmpty())
            previewMedia(this, m_scriptWaveform, m_project.assetPath(line.value("audio_asset").toString()),
                         "audio");
    }
    else if (tab == 5 || tab == 6)
        refreshGenerationHistory(tab == 6);
    else if (tab == 7)
    {
        for (const auto &v : m_project.items("assets"))
        {
            auto a = v.toObject();
            if (a.value("kind") == "audio")
                add(a, {a.value("name").toString(), durationText(a.value("duration").toDouble())});
        }
        fillTable(m_audioTable, rows, ids);
        if (m_audioTable->rowCount() && m_audioTable->currentRow() < 0)
            m_audioTable->selectRow(0);
    }
    else if (tab == 8)
    {
        for (const auto &v : m_project.items("clips"))
        {
            auto c = v.toObject();
            auto t = findItem(m_project.items("tracks"), c.value("track_id").toString());
            if (t.value("kind") != "dialogue" || c.value("scene_id").toString() != m_project.sceneId())
                continue;
            add(c,
                {findItem(m_project.items("assets"), c.value("asset_id").toString()).value("name").toString(),
                 findItem(m_project.items("characters"), t.value("speaker_id").toString())
                     .value("name")
                     .toString(),
                 QString("%1 / %2")
                     .arg(c.value("cues").toArray().size())
                     .arg(c.value("overrides").toArray().size())});
        }
        fillTable(m_lipTable, rows, ids);
        if (m_lipTable->rowCount() && m_lipTable->currentRow() < 0)
            m_lipTable->selectRow(0);
        auto selection = m_lipCharacters->currentItem()
                             ? m_lipCharacters->currentItem()->data(Qt::UserRole).toString()
                             : QString{};
        QSignalBlocker b(m_lipCharacters);
        m_lipCharacters->clear();
        for (const auto &v : m_project.items("characters"))
        {
            auto c = v.toObject();
            auto id = c.value("id").toString();
            auto *item = new QListWidgetItem(c.value("name").toString(), m_lipCharacters);
            item->setData(Qt::UserRole, id);
            item->setSizeHint({140, 56});
            auto ref = c.value("reference").toString(c.value("head").toString());
            setCardIcon(m_lipCharacters, item, m_project.assetPath(ref), "image");
            if (id == selection)
                m_lipCharacters->setCurrentItem(item);
        }
        if (m_lipCharacters->count() && m_lipCharacters->currentRow() < 0)
            m_lipCharacters->setCurrentRow(0);
        refreshLipDetails();
    }
    else if (tab == 9)
    {
        const auto jobs =
            m_project.isOpen()
                ? m_project.items("jobs")
                : QJsonDocument::fromJson(QSettings().value("global/jobs").toByteArray()).array();
        for (const auto &v : jobs)
        {
            auto j = v.toObject();
            auto state = j.value("state").toString();
            if (m_jobFilter->currentIndex() > 0 && state != m_jobFilter->currentText())
                continue;
            auto progress = j.value("progress").toInt(-1);
            add(j,
                {j.value("name").toString(), state, progress < 0 ? tr("—") : QString::number(progress) + "%",
                 durationText(j.value("elapsed_seconds").toDouble()),
                 j.value("error").toString(j.value("output").toString())});
        }
        fillTable(m_jobsTable, rows, ids);
        for (int i = 0; i < ids.size(); ++i)
        {
            auto j = findItem(jobs, ids[i]);
            auto progress = j.value("progress").toInt(-1);
            if (progress >= 0)
            {
                auto *bar = new QProgressBar;
                bar->setRange(0, 100);
                bar->setValue(progress);
                m_jobsTable->setCellWidget(i, 2, bar);
            }
            else
                m_jobsTable->removeCellWidget(i, 2);
            auto state = j.value("state").toString();
            auto *item = m_jobsTable->item(i, 1);
            if (item)
                item->setForeground(QColor(state == "Succeeded" ? "#69d692"
                                           : state == "Failed"  ? "#f18484"
                                           : state == "Running" ? "#9f9bf3"
                                                                : "#c3c4d2"));
        }
    }
    else if (tab == 10)
        refreshModels();
    else if (tab == 11)
        refreshExportOptions();
    m_refreshing = false;
}
} // namespace Studio
