#include "SceneDocument.h"

#include "Icons.h"
#include "SceneView.h"

#include "core/Project.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QDirIterator>
#include <QDropEvent>
#include <QFontDatabase>
#include <QFileDialog>
#include <QHeaderView>
#include <QJsonDocument>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPixmap>
#include <QScrollBar>
#include <QSet>
#include <QSplitter>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <set>

namespace lumen {

namespace {

constexpr size_t MaxUndo = 200;
constexpr int IdRole = Qt::UserRole + 1;
constexpr const char* ClipboardMime = "application/x-lumen2d-entities";

QString num(double v) { return QString::number(v, 'g', 10); }

// The scene tree: dragging items re-parents / re-orders them. The document
// reads the new structure back after each drop.
class SceneTree : public QTreeWidget
{
public:
    std::function<void()> beforeDrop, afterDrop;

protected:
    void dropEvent(QDropEvent* e) override
    {
        if (e->source() != this) {   // only moves within the tree
            e->ignore();
            return;
        }
        if (beforeDrop) beforeDrop();
        QTreeWidget::dropEvent(e);
        if (afterDrop) afterDrop();
    }
};

QIcon iconFor(const Entity& e)
{
    if (e.folder) return icons::folder();
    if (!e.image.isEmpty()) return icons::get("image");
    if (!e.text.isEmpty()) return icons::get("type");
    return icons::get("square", e.color.alpha() ? e.color : QColor());
}

} // namespace

SceneDocument::SceneDocument(const QString& filePath, const QString& projectRoot, QWidget* parent)
    : EditorDocument(parent)
    , m_path(filePath)
    , m_root(projectRoot)
    , m_view(new SceneView(&m_scene))
{
    m_view->setProjectRoot(projectRoot);
    Project project;
    QString ignored;
    if (Project::loadFromFolder(projectRoot, &project, &ignored)) {
        m_view->setBackground(project.background);
        m_view->setGameSize(QSize(project.windowWidth, project.windowHeight));
    }

    // ---- toolbar ----
    auto* bar = new QToolBar;
    bar->setIconSize(QSize(16, 16));
    bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    auto add = [&](const QString& icon, const QString& text, const QString& tip, auto slot) {
        QAction* a = bar->addAction(icons::get(icon), text);
        a->setToolTip(tip);
        connect(a, &QAction::triggered, this, slot);
        return a;
    };
    auto shortcut = [this](QAction* a, const char* keys) {
        a->setShortcut(QKeySequence(QString::fromLatin1(keys)));
        a->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        addAction(a);
    };
    add("square", "Box", "Add a coloured box", &SceneDocument::addBox);
    add("type", "Text", "Add a text label", &SceneDocument::addText);
    add("image", "Image", "Add an image from the project (or drop one from the Explorer)",
        [this] { addImage(); });
    add("folder-plus", "Folder", "Add an empty folder (to group entities, see Group)", &SceneDocument::addFolder);
    bar->addSeparator();
    m_groupAct = add("group", "Group", "Put the selected entities in a new folder (Ctrl+G)", &SceneDocument::groupSelected);
    shortcut(m_groupAct, "Ctrl+G");   // Go to Line (also Ctrl+G) is off while a scene tab is active
    m_ungroupAct = add("layers", "Ungroup", "Take everything out of the selected folders (Ctrl+Shift+G)",
                       &SceneDocument::ungroupSelected);
    shortcut(m_ungroupAct, "Ctrl+Shift+G");
    m_rotateAct = add("rotate-cw", QString(), "Rotate the selection 90 degrees clockwise (Ctrl+R; Ctrl+Shift+R the other way)",
                      [this] { rotateSelected(90); });
    shortcut(m_rotateAct, "Ctrl+R");
    auto* rotateBack = new QAction(this);
    connect(rotateBack, &QAction::triggered, this, [this] { rotateSelected(-90); });
    shortcut(rotateBack, "Ctrl+Shift+R");
    m_duplicateAct = add("duplicate", "Duplicate", "Duplicate the selection (Ctrl+D)", &SceneDocument::duplicateSelected);
    shortcut(m_duplicateAct, "Ctrl+D");
    m_deleteAct = add("trash", QString(), "Delete the selection and what's in it (Del)", &SceneDocument::deleteSelected);
    bar->addSeparator();
    m_undoAct = add("undo", QString(), "Undo (Ctrl+Z)", &SceneDocument::undo);
    m_redoAct = add("redo", QString(), "Redo (Ctrl+Y)", &SceneDocument::redo);
    bar->addSeparator();
    QAction* snapAct = add("magnet", "Snap", "Snap to the grid (and rotate in 15 degree steps); hold Alt to ignore",
                           [this](bool on) { m_view->snap = on; });
    snapAct->setCheckable(true);
    snapAct->setChecked(true);
    QAction* gridAct = add("grid", "Grid", "Show the grid", [this](bool on) { m_view->showGrid = on; m_view->update(); });
    gridAct->setCheckable(true);
    gridAct->setChecked(true);
    add("scan", "Frame All", "Show every entity (F)", [this] { m_view->frameAll(); });
    auto* hint = new QLabel("  Ctrl/Shift+click or drag a box to select several. Right-drag pans, right-click for more");
    hint->setObjectName("DimLabel");
    bar->addWidget(hint);

    // ---- entity tree + canvas ----
    auto* tree = new SceneTree;
    m_tree = tree;
    m_tree->setObjectName("SceneEntityList");
    m_tree->setHeaderHidden(true);
    m_tree->setIconSize(QSize(14, 14));
    m_tree->setIndentation(14);
    m_tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_tree->setDragDropMode(QAbstractItemView::InternalMove);
    m_tree->setDefaultDropAction(Qt::MoveAction);
    m_tree->setEditTriggers(QAbstractItemView::EditKeyPressed | QAbstractItemView::DoubleClicked);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tree->setToolTip("Drag entities onto others to put them inside (or between, to re-order). F2 renames.");
    tree->beforeDrop = [this] { pushUndo(); };
    tree->afterDrop = [this] { QTimer::singleShot(0, this, &SceneDocument::treeDropped); };

    auto* splitter = new QSplitter;
    splitter->addWidget(m_tree);
    splitter->addWidget(m_view);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({190, 800});

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(bar);
    layout->addWidget(splitter);

    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, &SceneDocument::treeSelectionChanged);
    connect(m_tree, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem* item) {
        if (m_updatingTree)
            return;
        const int i = m_scene.indexOf(item->data(0, IdRole).toInt());
        const QString name = item->text(0).trimmed();
        if (i < 0 || name.isEmpty() || name == m_scene.entities[size_t(i)].name) {
            QTimer::singleShot(0, this, &SceneDocument::refreshTree);   // put the old name back
            return;
        }
        pushUndo();
        m_scene.entities[size_t(i)].name = name;
        QTimer::singleShot(0, this, &SceneDocument::markEdited);      // not while the tree is busy
    });
    connect(m_tree, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        showContextMenu(m_tree->viewport()->mapToGlobal(pos));
    });
    connect(m_view, &SceneView::selectionChanged, this, [this] {
        syncTreeSelection();
        updateActions();
        emit selectionChanged();
    });
    connect(m_view, &SceneView::aboutToEdit, this, &SceneDocument::pushUndo);
    connect(m_view, &SceneView::edited, this, &SceneDocument::markEdited);
    connect(m_view, &SceneView::deleteRequested, this, &SceneDocument::deleteSelected);
    connect(m_view, &SceneView::contextMenuRequested, this, &SceneDocument::showContextMenu);
    connect(m_view, &SceneView::imageDropped, this, [this](const QString& rel, const QPointF& at) {
        addImage(rel, at);
    });

    updateActions();
    QTimer::singleShot(0, m_view, &SceneView::frameAll);   // once it has a size
}

// ---------------------------------------------------------------- file

void SceneDocument::setFilePath(const QString& path)
{
    m_path = path;
    emit titleChanged();
}

bool SceneDocument::load(QString* error)
{
    Scene loaded;
    if (!Scene::load(m_path, &loaded, error))
        return false;
    m_scene = loaded;
    m_undo.clear();
    m_redo.clear();
    m_revision = m_savedRevision = 0;
    m_view->setSelection({});
    m_view->reloadImages();
    refreshTree();
    updateActions();
    emit titleChanged();
    emit selectionChanged();
    rememberDisk();
    return true;
}

bool SceneDocument::save(QString* error)
{
    if (!m_scene.save(m_path, error))
        return false;
    m_savedRevision = m_revision;
    rememberDisk();
    emit titleChanged();
    return true;
}

bool SceneDocument::saveAs(const QString& newPath, QString* error)
{
    const QString old = m_path;
    m_path = newPath;
    if (!save(error)) {
        m_path = old;
        return false;
    }
    emit titleChanged();
    return true;
}

// ---------------------------------------------------------------- undo

void SceneDocument::pushUndo()
{
    m_undo.push_back(m_scene.entities);
    if (m_undo.size() > MaxUndo)
        m_undo.erase(m_undo.begin());
    m_redo.clear();
}

void SceneDocument::markEdited()
{
    const bool wasModified = isModified();
    ++m_revision;
    refreshTree();
    updateActions();
    if (!wasModified)
        emit titleChanged();
    emit selectionChanged();   // values in Properties changed
}

void SceneDocument::undo()
{
    if (m_undo.empty())
        return;
    m_redo.push_back(m_scene.entities);
    m_scene.entities = m_undo.back();
    m_undo.pop_back();
    m_view->dropMissingFromSelection();
    m_view->update();
    markEdited();
}

void SceneDocument::redo()
{
    if (m_redo.empty())
        return;
    m_undo.push_back(m_scene.entities);
    m_scene.entities = m_redo.back();
    m_redo.pop_back();
    m_view->dropMissingFromSelection();
    m_view->update();
    markEdited();
}

// ---------------------------------------------------------------- adding

QString SceneDocument::uniqueName(const QString& base) const
{
    auto taken = [this](const QString& n) {
        for (const Entity& e : m_scene.entities)
            if (e.name == n)
                return true;
        return false;
    };
    if (!taken(base))
        return base;
    for (int i = 2;; ++i)
        if (!taken(base + QString::number(i)))
            return base + QString::number(i);
}

int SceneDocument::targetParent() const
{
    const QList<int>& sel = m_view->selection();
    if (sel.size() == 1) {
        const int i = m_scene.indexOf(sel.first());
        if (i >= 0 && m_scene.entities[size_t(i)].folder)
            return sel.first();
    }
    return 0;
}

QStringList SceneDocument::fontChoices() const
{
    QStringList files;
    if (!m_root.isEmpty()) {
        const QDir root(m_root);
        QDirIterator it(root.absolutePath(), {"*.ttf", "*.otf", "*.ttc"}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString rel = root.relativeFilePath(it.next());
            if (!rel.startsWith("builds/") && !rel.startsWith('.') && !rel.contains("/."))
                files << rel;
        }
        files.sort(Qt::CaseInsensitive);
    }
    static const QStringList installed = [] {
        QStringList families;
        for (const QString& f : QFontDatabase::families())
            if (!QFontDatabase::isPrivateFamily(f) && !f.startsWith('@'))   // '@' = vertical CJK variants
                families << f;
        return families;
    }();
    return QStringList{"Default"} + files + installed;
}

void SceneDocument::addEntity(Entity e)
{
    pushUndo();
    e.id = m_scene.nextId();
    e.parent = targetParent();
    m_scene.entities.push_back(e);
    m_scene.normalize();
    m_view->update();
    markEdited();
    m_view->setSelection({e.id});
    m_view->setFocus();
}

void SceneDocument::addBox()
{
    Entity e;
    e.name = uniqueName("Box");
    const QPointF c = m_view->viewCentre();
    e.x = std::round((c.x() - e.w / 2) / 16) * 16;
    e.y = std::round((c.y() - e.h / 2) / 16) * 16;
    addEntity(e);
}

void SceneDocument::addText()
{
    Entity e;
    e.name = uniqueName("Label");
    e.text = "Text";
    e.w = 96;
    e.h = 32;
    e.color = QColor(0, 0, 0, 0);   // transparent box: only the text shows
    const QPointF c = m_view->viewCentre();
    e.x = std::round((c.x() - e.w / 2) / 16) * 16;
    e.y = std::round((c.y() - e.h / 2) / 16) * 16;
    addEntity(e);
}

void SceneDocument::addFolder()
{
    Entity e;
    e.name = uniqueName("Folder");
    e.folder = true;
    e.w = e.h = 0;
    addEntity(e);
}

void SceneDocument::addImage(const QString& relativePath, const QPointF& at)
{
    QString rel = relativePath;
    if (rel.isEmpty()) {
        const QString file = QFileDialog::getOpenFileName(this, "Add Image", QDir(m_root).filePath("assets"),
                                                          "Images (*.png *.jpg *.jpeg *.bmp *.gif *.svg)");
        if (file.isEmpty())
            return;
        rel = QDir(m_root).relativeFilePath(file);
        if (rel.startsWith("..")) {   // the exported game only contains the project folder
            QMessageBox::information(this, "Add Image", "Pick an image inside the project folder (e.g. in assets/).");
            return;
        }
    }
    const QPixmap pm(QDir(m_root).filePath(rel));
    Entity e;
    e.name = uniqueName(QFileInfo(rel).completeBaseName());
    e.image = rel;
    if (!pm.isNull()) {
        e.w = pm.width();
        e.h = pm.height();
    }
    const QPointF c = at.isNull() ? m_view->viewCentre() : at;
    e.x = c.x() - e.w / 2;
    e.y = c.y() - e.h / 2;
    addEntity(e);
}

// ---------------------------------------------------------------- selection edits

QList<int> SceneDocument::topLevelSelection() const
{
    const QList<int>& sel = m_view->selection();
    QList<int> out;
    for (const Entity& e : m_scene.entities) {   // scene order
        if (!sel.contains(e.id))
            continue;
        bool insideSelected = false;
        for (int p = e.parent, guard = 0; p && guard < 100000; ++guard) {
            if (sel.contains(p)) { insideSelected = true; break; }
            const int i = m_scene.indexOf(p);
            p = i < 0 ? 0 : m_scene.entities[size_t(i)].parent;
        }
        if (!insideSelected)
            out.append(e.id);
    }
    return out;
}

QList<int> SceneDocument::insertCopies(std::vector<Entity> source, const QPointF& offset, int topParent)
{
    std::map<int, int> newId;
    int next = m_scene.nextId();
    for (const Entity& e : source)
        newId[e.id] = next++;
    QList<int> tops;
    for (Entity& e : source) {
        const auto parent = newId.find(e.parent);
        const bool top = parent == newId.end();
        e.id = newId[e.id];
        e.parent = top ? (topParent >= 0 ? topParent : e.parent) : parent->second;
        if (top && e.parent && m_scene.indexOf(e.parent) < 0)
            e.parent = 0;   // pasting into a scene that doesn't have the original parent
        QString base = e.name;
        while (!base.isEmpty() && base.back().isDigit())
            base.chop(1);
        e.name = uniqueName(base.isEmpty() ? QStringLiteral("Entity") : base);
        e.x += offset.x();
        e.y += offset.y();
        m_scene.entities.push_back(e);
        if (top)
            tops.append(e.id);
    }
    m_scene.normalize();
    return tops;
}

void SceneDocument::duplicateSelected()
{
    const QList<int> moving = m_view->selectionWithDescendants();
    if (moving.isEmpty())
        return;
    std::vector<Entity> source;
    for (int id : moving)
        source.push_back(m_scene.entities[size_t(m_scene.indexOf(id))]);
    pushUndo();
    const QList<int> tops = insertCopies(source, QPointF(16, 16), -1);   // next to the originals
    m_view->update();
    markEdited();
    m_view->setSelection(tops);
}

void SceneDocument::deleteSelected()
{
    const QList<int> doomed = m_view->selectionWithDescendants();
    if (doomed.isEmpty())
        return;
    pushUndo();
    const QSet<int> gone(doomed.begin(), doomed.end());
    auto& list = m_scene.entities;
    list.erase(std::remove_if(list.begin(), list.end(), [&](const Entity& e) { return gone.contains(e.id); }), list.end());
    m_view->setSelection({});
    m_view->update();
    markEdited();
}

void SceneDocument::copy()
{
    const QList<int> moving = m_view->selectionWithDescendants();
    if (moving.isEmpty())
        return;
    std::vector<Entity> list;
    for (int id : moving)
        list.push_back(m_scene.entities[size_t(m_scene.indexOf(id))]);
    QJsonObject root;
    root["lumen"] = 1;
    root["entities"] = Scene::toJsonList(list);
    const QByteArray json = QJsonDocument(root).toJson(QJsonDocument::Indented);
    auto* mime = new QMimeData;
    mime->setData(ClipboardMime, json);
    mime->setText(QString::fromUtf8(json));   // readable if pasted into a text editor
    QApplication::clipboard()->setMimeData(mime);
    m_pasteCount = 0;
}

void SceneDocument::cut()
{
    if (m_view->selection().isEmpty())
        return;
    copy();
    deleteSelected();
    m_pasteCount = -1;   // the first paste goes back exactly where it was
}

void SceneDocument::paste()
{
    const QMimeData* mime = QApplication::clipboard()->mimeData();
    if (!mime)
        return;
    // Our own format, or scene JSON copied as text (e.g. from a .scene file).
    const QByteArray data = mime->hasFormat(ClipboardMime) ? mime->data(ClipboardMime) : mime->text().toUtf8();
    const QJsonDocument doc = QJsonDocument::fromJson(data);
    QJsonArray list;
    if (doc.isObject()) list = doc.object().value("entities").toArray();
    else if (doc.isArray()) list = doc.array();
    if (list.isEmpty())
        return;

    // Into a selected folder, else next to the selection, else at the top.
    int parent = targetParent();
    if (!parent && !m_view->selection().isEmpty()) {
        const int i = m_scene.indexOf(m_view->selection().last());
        parent = i < 0 ? 0 : m_scene.entities[size_t(i)].parent;
    }
    ++m_pasteCount;
    const double step = 16.0 * std::max(0, m_pasteCount);
    pushUndo();
    const QList<int> tops = insertCopies(Scene::fromJsonList(list, 1), QPointF(step, step), parent);
    m_view->update();
    markEdited();
    m_view->setSelection(tops);
    m_view->setFocus();
}

void SceneDocument::selectAll()
{
    QList<int> all;
    for (const Entity& e : m_scene.entities)
        all.append(e.id);
    m_view->setSelection(all);
}

void SceneDocument::groupSelected()
{
    const QList<int> tops = topLevelSelection();
    if (tops.isEmpty())
        return;
    pushUndo();
    const int first = m_scene.indexOf(tops.first());
    Entity folder;
    folder.folder = true;
    folder.w = folder.h = 0;
    folder.name = uniqueName("Group");
    folder.id = m_scene.nextId();
    folder.parent = m_scene.entities[size_t(first)].parent;
    // Where the first selected entity was, so the group stays in its place in the tree.
    m_scene.entities.insert(m_scene.entities.begin() + first, folder);
    for (Entity& e : m_scene.entities)
        if (tops.contains(e.id))
            e.parent = folder.id;
    m_scene.normalize();
    m_view->update();
    markEdited();
    m_view->setSelection({folder.id});
}

void SceneDocument::ungroupSelected()
{
    QList<int> folders;
    for (int id : m_view->selection())
        if (const int i = m_scene.indexOf(id); i >= 0 && m_scene.entities[size_t(i)].folder)
            folders.append(id);
    if (folders.isEmpty())
        return;
    pushUndo();
    QList<int> freed;
    for (int f : folders) {
        const int i = m_scene.indexOf(f);
        if (i < 0)
            continue;
        const int up = m_scene.entities[size_t(i)].parent;
        for (Entity& e : m_scene.entities)
            if (e.parent == f) {
                e.parent = up;
                freed.append(e.id);
            }
        m_scene.entities.erase(m_scene.entities.begin() + i);   // its children stay where they were
    }
    m_scene.normalize();
    m_view->update();
    markEdited();
    m_view->setSelection(freed);
}

void SceneDocument::rotateSelected(double degrees)
{
    m_view->rotateSelection(degrees);   // undo + edited come through the view's signals
}

// ---------------------------------------------------------------- tree

void SceneDocument::refreshTree()
{
    m_updatingTree = true;
    std::set<int> collapsed;
    for (QTreeWidgetItemIterator it(m_tree); *it; ++it)
        if ((*it)->childCount() && !(*it)->isExpanded())
            collapsed.insert((*it)->data(0, IdRole).toInt());
    const int scroll = m_tree->verticalScrollBar()->value();

    m_tree->clear();
    QHash<int, QTreeWidgetItem*> items;
    for (const Entity& e : m_scene.entities) {   // tree order: parents come first
        QTreeWidgetItem* parentItem = items.value(e.parent);
        auto* item = parentItem ? new QTreeWidgetItem(parentItem) : new QTreeWidgetItem(m_tree);
        item->setText(0, e.name);
        item->setIcon(0, iconFor(e));
        item->setData(0, IdRole, e.id);
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable
                       | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled);
        if (!e.visible)
            item->setForeground(0, QColor(128, 128, 128));
        if (e.folder)
            item->setToolTip(0, "Folder: groups entities. Not drawn, no physics.");
        items.insert(e.id, item);
    }
    m_tree->expandAll();
    for (int id : collapsed)
        if (QTreeWidgetItem* item = items.value(id))
            item->setExpanded(false);
    m_tree->verticalScrollBar()->setValue(scroll);
    m_updatingTree = false;
    syncTreeSelection();
}

void SceneDocument::syncTreeSelection()
{
    m_updatingTree = true;
    const QList<int>& sel = m_view->selection();
    QTreeWidgetItem* current = nullptr;
    for (QTreeWidgetItemIterator it(m_tree); *it; ++it) {
        const int id = (*it)->data(0, IdRole).toInt();
        const bool on = sel.contains(id);
        if ((*it)->isSelected() != on)
            (*it)->setSelected(on);
        if (on && id == sel.last())
            current = *it;
    }
    if (current) {
        m_tree->setCurrentItem(current, 0, QItemSelectionModel::NoUpdate);
        m_tree->scrollToItem(current);
    }
    m_updatingTree = false;
}

void SceneDocument::treeSelectionChanged()
{
    if (m_updatingTree)
        return;
    QList<int> ids;
    for (QTreeWidgetItemIterator it(m_tree, QTreeWidgetItemIterator::Selected); *it; ++it)
        ids.append((*it)->data(0, IdRole).toInt());
    // The item clicked last becomes the "current" one.
    if (QTreeWidgetItem* cur = m_tree->currentItem(); cur && cur->isSelected()) {
        ids.removeAll(cur->data(0, IdRole).toInt());
        ids.append(cur->data(0, IdRole).toInt());
    }
    m_view->setSelection(ids);
}

void SceneDocument::treeDropped()
{
    // Walk the tree as it is now: that's the new order and the new parents.
    std::vector<Entity> ordered;
    std::function<void(QTreeWidgetItem*, int)> walk = [&](QTreeWidgetItem* item, int parent) {
        const int i = m_scene.indexOf(item->data(0, IdRole).toInt());
        if (i < 0)
            return;
        Entity e = m_scene.entities[size_t(i)];
        e.parent = parent;
        ordered.push_back(e);
        for (int c = 0; c < item->childCount(); ++c)
            walk(item->child(c), e.id);
    };
    for (int t = 0; t < m_tree->topLevelItemCount(); ++t)
        walk(m_tree->topLevelItem(t), 0);

    bool changed = ordered.size() == m_scene.entities.size() ? false : true;
    for (size_t i = 0; !changed && i < ordered.size(); ++i)
        changed = ordered[i].id != m_scene.entities[i].id || ordered[i].parent != m_scene.entities[i].parent;
    if (!changed || ordered.size() != m_scene.entities.size()) {
        if (!m_undo.empty())
            m_undo.pop_back();   // nothing moved (or the tree lost track): no undo step
        refreshTree();
        return;
    }
    m_scene.entities = std::move(ordered);
    m_scene.normalize();
    m_view->update();
    markEdited();
}

void SceneDocument::showContextMenu(const QPoint& globalPos)
{
    const bool hasSel = !m_view->selection().isEmpty();
    QMenu menu;
    QMenu* addMenu = menu.addMenu(icons::get("plus"), "Add");
    addMenu->addAction(icons::get("square"), "Box", this, &SceneDocument::addBox);
    addMenu->addAction(icons::get("type"), "Text", this, &SceneDocument::addText);
    addMenu->addAction(icons::get("image"), "Image...", this, [this] { addImage(); });
    addMenu->addAction(icons::folder(), "Folder", this, &SceneDocument::addFolder);
    menu.addSeparator();
    menu.addAction(icons::get("scissors"), "Cut\tCtrl+X", this, &SceneDocument::cut)->setEnabled(hasSel);
    menu.addAction(icons::get("copy"), "Copy\tCtrl+C", this, &SceneDocument::copy)->setEnabled(hasSel);
    const QMimeData* clip = QApplication::clipboard()->mimeData();
    menu.addAction(icons::get("clipboard"), "Paste\tCtrl+V", this, &SceneDocument::paste)
        ->setEnabled(clip && (clip->hasFormat(ClipboardMime) || clip->hasText()));
    menu.addAction(icons::get("duplicate"), "Duplicate\tCtrl+D", this, &SceneDocument::duplicateSelected)->setEnabled(hasSel);
    menu.addAction(icons::get("trash"), "Delete\tDel", this, &SceneDocument::deleteSelected)->setEnabled(hasSel);
    menu.addSeparator();
    menu.addAction(icons::get("group"), "Group\tCtrl+G", this, &SceneDocument::groupSelected)->setEnabled(hasSel);
    menu.addAction(icons::get("layers"), "Ungroup\tCtrl+Shift+G", this, &SceneDocument::ungroupSelected)
        ->setEnabled(m_ungroupAct->isEnabled());
    menu.addAction(icons::get("rotate-cw"), "Rotate 90°\tCtrl+R", this, [this] { rotateSelected(90); })->setEnabled(hasSel);
    menu.addAction(icons::get("rotate-ccw"), "Rotate -90°\tCtrl+Shift+R", this, [this] { rotateSelected(-90); })->setEnabled(hasSel);
    menu.addSeparator();
    menu.addAction(icons::get("select-all"), "Select All\tCtrl+A", this, &SceneDocument::selectAll);
    menu.addAction(icons::get("scan"), "Frame All\tF", m_view, &SceneView::frameAll);
    menu.exec(globalPos);
}

void SceneDocument::updateActions()
{
    const QList<int>& sel = m_view->selection();
    const bool hasSel = !sel.isEmpty();
    bool anyFolder = false;
    for (int id : sel)
        if (const int i = m_scene.indexOf(id); i >= 0 && m_scene.entities[size_t(i)].folder)
            anyFolder = true;
    m_duplicateAct->setEnabled(hasSel);
    m_deleteAct->setEnabled(hasSel);
    m_groupAct->setEnabled(hasSel);
    m_ungroupAct->setEnabled(anyFolder);
    m_rotateAct->setEnabled(hasSel);
    m_undoAct->setEnabled(canUndo());
    m_redoAct->setEnabled(canRedo());
}

QString SceneDocument::selectionTitle() const
{
    const QList<int>& sel = m_view->selection();
    if (sel.size() > 1)
        return QStringLiteral("%1 entities").arg(sel.size());
    if (sel.size() == 1)
        if (const int i = m_scene.indexOf(sel.first()); i >= 0)
            return m_scene.entities[size_t(i)].name;
    return QFileInfo(m_path).fileName();
}

// ---------------------------------------------------------------- properties

QList<PropertyGroup> SceneDocument::propertyGroups()
{
    const QList<int> sel = m_view->selection();
    QList<int> ents, folders;
    for (int id : sel)
        if (const int i = m_scene.indexOf(id); i >= 0)
            (m_scene.entities[size_t(i)].folder ? folders : ents).append(id);

    if (sel.isEmpty()) {
        PropertyGroup g{"Scene", {}};
        g.add("File", QFileInfo(m_path).fileName());
        g.add("Entities", QString::number(m_scene.entities.size()));
        g.add("Use in a script", QStringLiteral("world.loadScene(\"%1\")").arg(QDir(m_root).relativeFilePath(m_path)));
        g.add("Tip", "Click an entity to edit it here (Ctrl+click: several)");
        return {g};
    }

    // Every setter edits all of `ids` with one undo step.
    auto setterFor = [this](QList<int> ids, std::function<bool(Entity&, const QString&, PropertyEditResult&)> apply) {
        return [this, ids, apply](const QString& value, PropertyEditResult& result) {
            const std::vector<Entity> before = m_scene.entities;
            pushUndo();
            for (int id : ids) {
                const int i = m_scene.indexOf(id);
                if (i >= 0 && !apply(m_scene.entities[size_t(i)], value, result)) {
                    m_scene.entities = before;
                    m_undo.pop_back();
                    return false;
                }
            }
            m_view->update();
            markEdited();
            return true;
        };
    };
    // The value if all of `ids` agree, else blank.
    auto common = [this](const QList<int>& ids, std::function<QString(const Entity&)> get) {
        QString value;
        bool first = true;
        for (int id : ids) {
            const QString v = get(m_scene.entities[size_t(m_scene.indexOf(id))]);
            if (first) { value = v; first = false; }
            else if (v != value) return QString();
        }
        return value;
    };
    auto nameRow = [&](PropertyGroup& g, const QList<int>& ids) {
        g.addEditable("Name", common(ids, [](const Entity& e) { return e.name; }), PropertyRow::Text,
                      setterFor(ids, [](Entity& e, const QString& v, PropertyEditResult& r) {
            if (v.trimmed().isEmpty()) { r.error = "The name can't be empty."; return false; }
            e.name = v.trimmed();
            return true;
        }));
    };

    if (ents.isEmpty()) {   // only folders
        PropertyGroup g{"Folder", {}};
        nameRow(g, folders);
        int inside = 0;
        for (int id : m_view->selectionWithDescendants())
            inside += !folders.contains(id);
        g.add("Contains", QStringLiteral("%1 entities").arg(inside));
        g.add("In scripts", folders.size() == 1
                                ? QStringLiteral("world.find(\"%1\"):getChildren()").arg(m_scene.entities[size_t(m_scene.indexOf(folders.first()))].name)
                                : QString("entity:getChildren()"));
        g.add("Tip", "Drag entities onto it in the tree, or select some and press Ctrl+G");
        return {g};
    }

    const QList<int> ids = ents;   // properties below apply to these (not to selected folders)
    auto setter = [&](std::function<bool(Entity&, const QString&, PropertyEditResult&)> apply) { return setterFor(ids, apply); };
    auto value = [&](std::function<QString(const Entity&)> get) { return common(ids, get); };
    auto boolText = [](bool b) { return QString(b ? "true" : "false"); };
    auto number = [&](double Entity::*field) {
        return setter([field](Entity& e, const QString& v, PropertyEditResult& r) {
            bool ok = false;
            const double d = v.toDouble(&ok);
            if (!ok) { r.error = "Not a number: " + v; return false; }
            e.*field = d;
            return true;
        });
    };
    auto numberValue = [&](double Entity::*field) { return value([field](const Entity& e) { return num(e.*field); }); };
    auto flag = [&](bool Entity::*field) {
        return setter([field](Entity& e, const QString& v, PropertyEditResult&) { e.*field = v == "true"; return true; });
    };
    auto flagValue = [&](bool Entity::*field) { return value([field, boolText](const Entity& e) { return boolText(e.*field); }); };

    PropertyGroup ident{"Entity", {}};
    if (ids.size() > 1)
        ident.add("Editing", QStringLiteral("%1 entities (blank = they differ)").arg(ids.size()));
    nameRow(ident, ids);
    ident.addEditable("Visible", flagValue(&Entity::visible), PropertyRow::Bool, flag(&Entity::visible));
    ident.addEditable("Z (draw order)", value([](const Entity& e) { return QString::number(e.z); }), PropertyRow::Integer,
                      setter([](Entity& e, const QString& v, PropertyEditResult&) { e.z = v.toInt(); return true; }))
        .min = -100000;
    if (ids.size() == 1) {
        const Entity& e = m_scene.entities[size_t(m_scene.indexOf(ids.first()))];
        const int p = m_scene.indexOf(e.parent);
        ident.add("Parent", p < 0 ? QString("(none)") : m_scene.entities[size_t(p)].name);
    }

    PropertyGroup transform{"Transform", {}};
    transform.addEditable("X", numberValue(&Entity::x), PropertyRow::Number, number(&Entity::x));
    transform.addEditable("Y", numberValue(&Entity::y), PropertyRow::Number, number(&Entity::y));
    transform.addEditable("Width", numberValue(&Entity::w), PropertyRow::Number, number(&Entity::w));
    transform.addEditable("Height", numberValue(&Entity::h), PropertyRow::Number, number(&Entity::h));
    transform.addEditable("Rotation", numberValue(&Entity::rotation), PropertyRow::Number, number(&Entity::rotation));

    PropertyGroup look{"Appearance", {}};
    look.addEditable("Color", value([](const Entity& e) { return e.color.alpha() == 255 ? e.color.name() : e.color.name(QColor::HexArgb); }),
                     PropertyRow::Color, setter([](Entity& e, const QString& v, PropertyEditResult& r) {
        const QColor c(v);
        if (!c.isValid()) { r.error = "Not a colour: " + v; return false; }
        e.color = c;
        return true;
    }));
    look.addPath("Image", value([](const Entity& e) { return e.image; }), {"png", "jpg", "jpeg", "bmp", "gif", "svg"},
                 setter([this](Entity& e, const QString& v, PropertyEditResult& r) {
        if (!v.isEmpty() && !QFileInfo::exists(QDir(m_root).filePath(v))) {
            r.error = "No such file in the project: " + v;
            return false;
        }
        e.image = v;
        return true;
    }));

    PropertyGroup text{"Text", {}};
    text.addEditable("Text", value([](const Entity& e) { return e.text; }), PropertyRow::Text,
                     setter([](Entity& e, const QString& v, PropertyEditResult&) { e.text = v; return true; }));
    text.addChoice("Font", value([](const Entity& e) { return e.font.isEmpty() ? QString("Default") : e.font; }),
                   fontChoices(), setter([this](Entity& e, const QString& v, PropertyEditResult& r) {
        const QString f = v.trimmed();
        if (f.isEmpty() || f.compare("Default", Qt::CaseInsensitive) == 0) { e.font.clear(); return true; }
        const QString lower = f.toLower();
        if ((lower.endsWith(".ttf") || lower.endsWith(".otf") || lower.endsWith(".ttc"))
            && !QFileInfo::exists(QDir(m_root).filePath(f))) {
            r.error = "No such font file in the project: " + f;
            return false;
        }
        e.font = f;
        return true;
    }), true);
    text.addEditable("Size", numberValue(&Entity::textSize), PropertyRow::Number,
                     setter([](Entity& e, const QString& v, PropertyEditResult& r) {
        bool ok = false;
        const double s = v.toDouble(&ok);
        if (!ok || s <= 0) { r.error = "The text size must be a number greater than 0"; return false; }
        e.textSize = s;
        return true;
    }));
    text.addEditable("Scaled (fit box)", flagValue(&Entity::textScaled), PropertyRow::Bool, flag(&Entity::textScaled));
    text.addEditable("Color", value([](const Entity& e) { return e.textColor.alpha() == 255 ? e.textColor.name() : e.textColor.name(QColor::HexArgb); }),
                     PropertyRow::Color, setter([](Entity& e, const QString& v, PropertyEditResult& r) {
        const QColor c(v);
        if (!c.isValid()) { r.error = "Not a colour: " + v; return false; }
        e.textColor = c;
        return true;
    }));
    text.addEditable("Bold", flagValue(&Entity::bold), PropertyRow::Bool, flag(&Entity::bold));
    text.addEditable("Italic", flagValue(&Entity::italic), PropertyRow::Bool, flag(&Entity::italic));
    text.addEditable("Underline", flagValue(&Entity::underline), PropertyRow::Bool, flag(&Entity::underline));
    text.addEditable("Wrap", flagValue(&Entity::textWrap), PropertyRow::Bool, flag(&Entity::textWrap));
    auto alignRow = [&](const QString& name, TextAlign Entity::*field, bool horizontal) {
        const QStringList names = horizontal ? QStringList{"left", "center", "right"} : QStringList{"top", "center", "bottom"};
        text.addChoice(name, value([field, horizontal](const Entity& e) { return textAlignName(e.*field, horizontal); }), names,
                       setter([field, horizontal](Entity& e, const QString& v, PropertyEditResult& r) {
            if (!parseTextAlign(v, horizontal, &(e.*field))) {
                r.error = QString("Pick %1").arg(textAlignChoices(horizontal));
                return false;
            }
            return true;
        }));
    };
    alignRow("Align", &Entity::textXAlign, true);
    alignRow("Vertical align", &Entity::textYAlign, false);

    PropertyGroup phys{"Physics", {}};
    phys.addEditable("Solid", flagValue(&Entity::solid), PropertyRow::Bool, flag(&Entity::solid));
    phys.addEditable("Physics body", flagValue(&Entity::physics), PropertyRow::Bool, flag(&Entity::physics));
    phys.addEditable("Anchored", flagValue(&Entity::anchored), PropertyRow::Bool, flag(&Entity::anchored));
    phys.addEditable("Mass", numberValue(&Entity::mass), PropertyRow::Number,
                     setter([](Entity& e, const QString& v, PropertyEditResult& r) {
                         bool ok = false;
                         const double m = v.toDouble(&ok);
                         if (!ok || m <= 0) {
                             r.error = "Mass must be a number greater than 0";
                             return false;
                         }
                         e.mass = m;
                         return true;
                     }));
    phys.addEditable("Gravity scale", numberValue(&Entity::gravityScale), PropertyRow::Number, number(&Entity::gravityScale));
    phys.addEditable("Friction", numberValue(&Entity::friction), PropertyRow::Number, number(&Entity::friction));
    phys.addEditable("Bounciness", numberValue(&Entity::bounciness), PropertyRow::Number, number(&Entity::bounciness));
    phys.addEditable("Lock rotation", flagValue(&Entity::lockRotation), PropertyRow::Bool, flag(&Entity::lockRotation));
    return {ident, transform, look, text, phys};
}

} // namespace lumen
