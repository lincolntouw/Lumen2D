#include "TabSwitcher.h"

#include <QLabel>
#include <QListWidget>
#include <QVBoxLayout>

namespace lumen {

TabSwitcher::TabSwitcher(QWidget* parent)
    : QFrame(parent, Qt::ToolTip | Qt::FramelessWindowHint)
    , m_list(new QListWidget)
    , m_detail(new QLabel)
{
    setObjectName("TabSwitcher");   // styled in core/Theme.cpp
    setAttribute(Qt::WA_ShowWithoutActivating);
    auto* title = new QLabel("Open tabs");
    title->setObjectName("DimLabel");
    m_detail->setObjectName("DimLabel");
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setIconSize(QSize(16, 16));
    m_list->setFocusPolicy(Qt::NoFocus);
    m_list->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    connect(m_list, &QListWidget::currentRowChanged, this, [this](int row) {
        m_detail->setText(row >= 0 && row < m_entries.size() ? m_entries[row].detail : QString());
    });

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 6, 8, 6);
    layout->addWidget(title);
    layout->addWidget(m_list);
    layout->addWidget(m_detail);
}

void TabSwitcher::popup(const QList<Entry>& entries, int startRow, QWidget* over)
{
    m_entries = entries;
    m_list->clear();
    for (const Entry& e : entries)
        m_list->addItem(new QListWidgetItem(e.icon, e.title));
    const int rowHeight = m_list->sizeHintForRow(0) > 0 ? m_list->sizeHintForRow(0) : 20;
    m_list->setFixedHeight(rowHeight * int(qMin<qsizetype>(entries.size(), 14)) + 4);
    setFixedWidth(360);
    m_list->setCurrentRow(qBound(0, startRow, int(entries.size()) - 1));
    adjustSize();

    // Centred near the top of the tab area.
    const QPoint centre = over->mapToGlobal(QPoint(over->width() / 2, 60));
    move(centre.x() - width() / 2, centre.y());
    show();
    raise();
}

void TabSwitcher::step(int delta)
{
    const int n = m_list->count();
    if (n == 0)
        return;
    m_list->setCurrentRow(((m_list->currentRow() + delta) % n + n) % n);
}

int TabSwitcher::chosenTab() const
{
    const int row = m_list->currentRow();
    return row >= 0 && row < m_entries.size() ? m_entries[row].tabIndex : -1;
}

} // namespace lumen
