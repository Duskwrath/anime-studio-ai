#include "pagehelpers.h"
namespace Studio
{
QWidget *MainWindow::page(const QString &title, const QString &subtitle, QVBoxLayout **layout)
{
    auto *w = new QWidget;
    w->setObjectName("studioPage");
    auto *l = new QVBoxLayout(w);
    l->setContentsMargins(14, 16, 14, 12);
    l->setSpacing(10);
    auto *h = new QLabel(title);
    h->setObjectName("pageTitle");
    l->addWidget(h);
    auto *s = new QLabel(subtitle);
    s->setObjectName("subtitle");
    s->setWordWrap(true);
    if (!subtitle.isEmpty())
        l->addWidget(s);
    else
        s->hide();
    *layout = l;
    return w;
}
QTableWidget *MainWindow::table(QVBoxLayout *layout, const QStringList &headers)
{
    auto *t = new QTableWidget(0, headers.size());
    t->setHorizontalHeaderLabels(headers);
    t->horizontalHeader()->setStretchLastSection(true);
    t->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    t->verticalHeader()->hide();
    t->verticalHeader()->setDefaultSectionSize(38);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setAlternatingRowColors(true);
    layout->addWidget(t, 1);
    return t;
}
void MainWindow::fillTable(QTableWidget *t, const QList<QStringList> &rows, const QStringList &ids)
{
    QSignalBlocker blocker(t);
    const auto selected = selectedId(t);
    t->setRowCount(rows.size());
    for (int i = 0; i < rows.size(); i++)
    {
        for (int j = 0; j < rows[i].size(); j++)
        {
            auto *item = new QTableWidgetItem(rows[i][j]);
            item->setData(Qt::UserRole, ids.value(i));
            t->setItem(i, j, item);
        }
        if (ids.value(i) == selected)
            t->selectRow(i);
    }
}
QString MainWindow::selectedId(QTableWidget *t) const
{
    return t && t->currentRow() >= 0 && t->item(t->currentRow(), 0)
               ? t->item(t->currentRow(), 0)->data(Qt::UserRole).toString()
               : QString{};
}
QString MainWindow::chooseAsset(const QString &kind, const QString &title)
{
    QStringList labels, ids;
    for (const auto &v : m_project.items("assets"))
    {
        const auto a = v.toObject();
        if (!kind.isEmpty() && a.value("kind").toString() != kind)
            continue;
        labels << a.value("name").toString() + " [" + a.value("id").toString().left(6) + "]";
        ids << a.value("id").toString();
    }
    if (labels.isEmpty())
    {
        showError(tr("Import a compatible asset first."));
        return {};
    }
    bool ok = false;
    auto label = QInputDialog::getItem(this, title.isEmpty() ? tr("Choose asset") : title, tr("Asset"),
                                       labels, 0, false, &ok);
    return ok ? ids.value(labels.indexOf(label)) : QString{};
}
QString MainWindow::chooseCharacter()
{
    QStringList names, ids;
    for (const auto &v : m_project.items("characters"))
    {
        auto c = v.toObject();
        names << c.value("name").toString() + " [" + c.value("id").toString().left(6) + "]";
        ids << c.value("id").toString();
    }
    if (names.isEmpty())
    {
        showError(tr("Create a character first."));
        return {};
    }
    bool ok = false;
    auto name = QInputDialog::getItem(this, tr("Speaker"), tr("Character"), names, 0, false, &ok);
    return ok ? ids.value(names.indexOf(name)) : QString{};
}
} // namespace Studio
