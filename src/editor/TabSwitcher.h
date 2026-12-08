#pragma once
// TabSwitcher: the Ctrl+Tab popup. Like in Visual Studio / VS Code, tabs are
// listed most-recently-used first; hold Ctrl and press Tab (Shift+Tab goes
// back) to move through the list, release Ctrl to switch. A quick
// Ctrl+Tab tap jumps straight to the previous tab.
//
// CenterTabs drives it; this class only shows the list.

#include <QFrame>
#include <QIcon>

class QListWidget;
class QLabel;

namespace lumen {

class TabSwitcher : public QFrame
{
    Q_OBJECT
public:
    struct Entry { QIcon icon; QString title; QString detail; int tabIndex; };

    explicit TabSwitcher(QWidget* parent);

    void popup(const QList<Entry>& entries, int startRow, QWidget* over);
    void step(int delta);          // +1 / -1, wraps around
    int chosenTab() const;         // tab index of the selected row, or -1

private:
    QListWidget* m_list;
    QLabel* m_detail;
    QList<Entry> m_entries;
};

} // namespace lumen
