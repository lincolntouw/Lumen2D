#include "ExplorerPanel.h"

#include "core/Icons.h"

#include <QAbstractFileIconProvider>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QProcess>
#include <QSortFilterProxyModel>
#include <QStackedWidget>
#include <QTreeView>
#include <QVBoxLayout>

namespace lumen {

// ---------------------------------------------------------------------------
// Icons per file type (see Icons.cpp).
class ExplorerIconProvider : public QAbstractFileIconProvider
{
public:
    QIcon icon(IconType type) const override { return type == Folder ? icons::folder() : icons::file(); }
    QIcon icon(const QFileInfo& info) const override { return icons::forFile(info); }
};

// Hides build output / dot-folders, sorts folders first, and filters by name.
class ExplorerFilterModel : public QSortFilterProxyModel
{
public:
    // Top-level folders of a project that the Explorer doesn't show.
    static bool isHiddenTopLevel(const QString& name)
    {
        return name == "builds" || name.startsWith('.');
    }

    void setRoot(const QString& root)
    {
        m_root = QDir::cleanPath(root);
        invalidateFilter();
    }

protected:
    QFileSystemModel* fs() const { return static_cast<QFileSystemModel*>(sourceModel()); }

    bool filterAcceptsRow(int row, const QModelIndex& parent) const override
    {
        const QModelIndex idx = fs()->index(row, 0, parent);
        const QString path = QDir::cleanPath(fs()->filePath(idx));

        // The project folder itself and its parents (C:, Users, ...) must stay,
        // otherwise the tree loses its root.
        if (m_root.startsWith(path, Qt::CaseInsensitive))
            return true;
        if (!path.startsWith(m_root + '/', Qt::CaseInsensitive))
            return false;

        const QString rel = path.mid(m_root.length() + 1);
        if (!rel.contains('/') && isHiddenTopLevel(rel))
            return false;
        // types/ with Studio's lumen.d.luau is only for VS Code (like .vscode/).
        if (rel.compare("types", Qt::CaseInsensitive) == 0 && QFileInfo::exists(path + "/lumen.d.luau"))
            return false;
        return QSortFilterProxyModel::filterAcceptsRow(row, parent);
    }

    bool lessThan(const QModelIndex& a, const QModelIndex& b) const override
    {
        const bool aDir = fs()->isDir(a);
        const bool bDir = fs()->isDir(b);
        if (aDir != bDir)
            return aDir;
        return QString::compare(fs()->fileName(a), fs()->fileName(b), Qt::CaseInsensitive) < 0;
    }

private:
    QString m_root;
};

// ---------------------------------------------------------------------------

ExplorerPanel::ExplorerPanel(QWidget* parent)
    : QWidget(parent)
    , m_model(new QFileSystemModel(this))
    , m_proxy(new ExplorerFilterModel)
    , m_tree(new QTreeView)
    , m_filter(new QLineEdit)
    , m_stack(new QStackedWidget)
{
    m_proxy->setParent(this);
    m_model->setIconProvider(new ExplorerIconProvider);
    m_model->setReadOnly(false);   // allows rename + drag/drop moves
    m_model->setFilter(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden);

    m_proxy->setSourceModel(m_model);
    m_proxy->setRecursiveFilteringEnabled(true);
    m_proxy->setFilterCaseSensitivity(Qt::CaseInsensitive);
    m_proxy->setDynamicSortFilter(true);
    m_proxy->sort(0);

    m_tree->setModel(m_proxy);
    m_tree->setHeaderHidden(true);
    for (int c = 1; c < m_model->columnCount(); ++c)
        m_tree->hideColumn(c);
    m_tree->setEditTriggers(QAbstractItemView::EditKeyPressed);
    m_tree->setDragDropMode(QAbstractItemView::InternalMove);   // no drops from outside apps
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tree->setIndentation(14);
    m_tree->setAnimated(true);

    m_filter->setPlaceholderText("Filter files (Ctrl+Shift+X)");
    m_filter->setClearButtonEnabled(true);

    auto* placeholder = new QLabel("No folder open.\n\nFile > Open Folder...");
    placeholder->setAlignment(Qt::AlignCenter);
    placeholder->setObjectName("DimLabel");

    auto* treePage = new QWidget;
    auto* treeLayout = new QVBoxLayout(treePage);
    treeLayout->setContentsMargins(0, 0, 0, 0);
    treeLayout->setSpacing(0);
    treeLayout->addWidget(m_filter);
    treeLayout->addWidget(m_tree);

    m_stack->addWidget(placeholder);
    m_stack->addWidget(treePage);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_stack);

    // Keyboard shortcuts that only apply while the tree has focus.
    auto addTreeAction = [this](const QKeySequence& keys, void (ExplorerPanel::*slot)()) {
        auto* a = new QAction(m_tree);
        a->setShortcut(keys);
        a->setShortcutContext(Qt::WidgetShortcut);
        connect(a, &QAction::triggered, this, slot);
        m_tree->addAction(a);
    };
    addTreeAction(QKeySequence(Qt::Key_F2), &ExplorerPanel::renameSelected);
    addTreeAction(QKeySequence::Delete, &ExplorerPanel::deleteSelected);

    auto* focusFilter = new QAction(this);
    focusFilter->setShortcut(QKeySequence("Ctrl+Shift+X"));
    focusFilter->setShortcutContext(Qt::WindowShortcut);
    connect(focusFilter, &QAction::triggered, m_filter, [this] { m_filter->setFocus(); m_filter->selectAll(); });
    addAction(focusFilter);

    connect(m_filter, &QLineEdit::textChanged, this, [this](const QString& text) {
        m_proxy->setFilterFixedString(text);
        m_tree->setRootIndex(m_proxy->mapFromSource(m_model->index(m_root)));
        if (!text.isEmpty())
            m_tree->expandAll();
    });
    connect(m_tree, &QTreeView::activated, this, [this](const QModelIndex& idx) {
        const QString path = pathAt(idx);
        if (QFileInfo(path).isFile())
            emit fileActivated(path);
    });
    connect(m_tree->selectionModel(), &QItemSelectionModel::currentChanged, this,
            [this](const QModelIndex& current) { emit selectionChanged(pathAt(current)); });
    connect(m_tree, &QTreeView::customContextMenuRequested, this, &ExplorerPanel::showContextMenu);
    connect(m_model, &QFileSystemModel::fileRenamed, this,
            [this](const QString& dir, const QString& oldName, const QString& newName) {
        emit fileRenamed(QDir(dir).filePath(oldName), QDir(dir).filePath(newName));
    });
}

void ExplorerPanel::setRoot(const QString& dir)
{
    m_root = dir.isEmpty() ? QString() : QDir::cleanPath(QDir(dir).absolutePath());
    m_filter->clear();
    if (m_root.isEmpty()) {
        m_stack->setCurrentIndex(0);
        emit selectionChanged({});
        return;
    }
    m_proxy->setRoot(m_root);
    m_model->setRootPath(m_root);
    m_tree->setRootIndex(m_proxy->mapFromSource(m_model->index(m_root)));
    m_stack->setCurrentIndex(1);
    emit selectionChanged(m_root);   // show project folder properties by default
}

QString ExplorerPanel::pathAt(const QModelIndex& proxyIndex) const
{
    if (!proxyIndex.isValid())
        return {};
    return m_model->filePath(m_proxy->mapToSource(proxyIndex));
}

QString ExplorerPanel::selectedPath() const
{
    return pathAt(m_tree->currentIndex());
}

QString ExplorerPanel::targetFolder() const
{
    const QString sel = selectedPath();
    if (sel.isEmpty())
        return m_root;
    const QFileInfo info(sel);
    return info.isDir() ? sel : info.absolutePath();
}

void ExplorerPanel::newScript()
{
    if (m_root.isEmpty())
        return;
    bool ok = false;
    QString name = QInputDialog::getText(this, "New Script", "Script name:", QLineEdit::Normal, "NewScript", &ok).trimmed();
    if (!ok || name.isEmpty())
        return;
    if (!name.endsWith(".luau") && !name.endsWith(".lua"))
        name += ".luau";

    const QString path = QDir(targetFolder()).filePath(name);
    if (QFile::exists(path)) {
        QMessageBox::warning(this, "New Script", name + " already exists.");
        return;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, "New Script", "Could not create " + QDir::toNativeSeparators(path));
        return;
    }
    const QString base = QFileInfo(name).completeBaseName();
    file.write(QStringLiteral("-- %1\n\nprint(\"Hello from %1!\")\n").arg(base).toUtf8());
    file.close();
    emit fileActivated(path);
}

void ExplorerPanel::newScene()
{
    if (m_root.isEmpty())
        return;
    bool ok = false;
    QString name = QInputDialog::getText(this, "New Scene", "Scene name:", QLineEdit::Normal, "Level1", &ok).trimmed();
    if (!ok || name.isEmpty())
        return;
    if (!name.endsWith(".scene"))
        name += ".scene";

    // Keep the project tidy: scenes made at the root go into scenes/.
    QDir folder(targetFolder());
    if (QDir(m_root) == folder) {
        folder.mkpath("scenes");
        folder.cd("scenes");
    }
    const QString path = folder.filePath(name);
    if (QFile::exists(path)) {
        QMessageBox::warning(this, "New Scene", name + " already exists.");
        return;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, "New Scene", "Could not create " + QDir::toNativeSeparators(path));
        return;
    }
    file.write("{\n    \"lumen\": 1,\n    \"entities\": []\n}\n");
    file.close();
    emit fileActivated(path);
}

void ExplorerPanel::newFolder()
{
    if (m_root.isEmpty())
        return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, "New Folder", "Folder name:", QLineEdit::Normal, "NewFolder", &ok).trimmed();
    if (!ok || name.isEmpty())
        return;
    if (!QDir(targetFolder()).mkdir(name))
        QMessageBox::warning(this, "New Folder", "Could not create folder '" + name + "'.");
}

void ExplorerPanel::renameSelected()
{
    const QModelIndex idx = m_tree->currentIndex();
    if (idx.isValid() && pathAt(idx) != m_root)
        m_tree->edit(idx);
}

void ExplorerPanel::deleteSelected()
{
    const QString path = selectedPath();
    if (path.isEmpty() || QDir::cleanPath(path) == m_root)
        return;
    const QString name = QFileInfo(path).fileName();
    if (QMessageBox::question(this, "Delete", QStringLiteral("Move '%1' to the Recycle Bin?").arg(name))
        != QMessageBox::Yes)
        return;
    if (!QFile::moveToTrash(path))
        QMessageBox::warning(this, "Delete", "Could not move '" + name + "' to the Recycle Bin.");
}

void ExplorerPanel::revealSelected()
{
    const QString path = selectedPath().isEmpty() ? m_root : selectedPath();
    if (path.isEmpty())
        return;
    QProcess::startDetached("explorer.exe", {"/select,", QDir::toNativeSeparators(path)});
}

void ExplorerPanel::showContextMenu(const QPoint& pos)
{
    if (m_root.isEmpty())
        return;
    const QModelIndex idx = m_tree->indexAt(pos);
    if (!idx.isValid())
        m_tree->setCurrentIndex({});   // so "New ..." targets the project root
    const QString path = pathAt(idx);
    const bool isFile = !path.isEmpty() && QFileInfo(path).isFile();

    QMenu menu;
    if (isFile)
        menu.addAction(icons::get("file-open"), "Open", [this, path] { emit fileActivated(path); });
    menu.addAction(icons::script(), "New Script...", this, &ExplorerPanel::newScript);
    menu.addAction(icons::scene(), "New Scene...", this, &ExplorerPanel::newScene);
    menu.addAction(icons::folder(), "New Folder...", this, &ExplorerPanel::newFolder);
    if (idx.isValid()) {
        menu.addSeparator();
        menu.addAction(icons::get("type"), "Rename\tF2", this, &ExplorerPanel::renameSelected);
        menu.addAction(icons::get("trash"), "Delete\tDel", this, &ExplorerPanel::deleteSelected);
        menu.addAction(icons::get("copy"), "Copy Path", [path] { QApplication::clipboard()->setText(QDir::toNativeSeparators(path)); });
    }
    menu.addSeparator();
    menu.addAction(icons::get("folder-output"), "Show in File Explorer", this, &ExplorerPanel::revealSelected);
    menu.exec(m_tree->viewport()->mapToGlobal(pos));
}

} // namespace lumen
