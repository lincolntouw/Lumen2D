#pragma once
// ExplorerPanel: Studio-style tree of every file in the open project folder.
// Supports filtering, rename (F2), delete to Recycle Bin (Del), drag & drop
// moves, and creating scripts/folders from the right-click menu.

#include <QWidget>

class QFileSystemModel;
class QLineEdit;
class QModelIndex;
class QStackedWidget;
class QTreeView;

namespace lumen {

class ExplorerFilterModel;

class ExplorerPanel : public QWidget
{
    Q_OBJECT
public:
    explicit ExplorerPanel(QWidget* parent = nullptr);

    void setRoot(const QString& dir);   // empty => "no folder open" placeholder
    QString root() const { return m_root; }
    QString selectedPath() const;

public slots:
    void newScript();
    void newScene();     // at the project root it goes into scenes/
    void newFolder();
    void renameSelected();
    void deleteSelected();
    void revealSelected();

signals:
    void fileActivated(const QString& path);       // double-click / Enter on a file
    void selectionChanged(const QString& path);    // empty when nothing selected
    void fileRenamed(const QString& oldPath, const QString& newPath);

private:
    QString pathAt(const QModelIndex& proxyIndex) const;
    QString targetFolder() const;   // where "New ..." puts things
    void showContextMenu(const QPoint& pos);

    QString m_root;
    QFileSystemModel* m_model;
    ExplorerFilterModel* m_proxy;
    QTreeView* m_tree;
    QLineEdit* m_filter;
    QStackedWidget* m_stack;
};

} // namespace lumen
