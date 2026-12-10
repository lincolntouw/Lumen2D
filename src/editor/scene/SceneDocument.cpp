#include "SceneDocument.h"

#include "core/Icons.h"
#include "core/EntityClass.h"
#include "core/EntityPropertyRows.h"
#include "SceneView.h"

#include "core/EntityProperties.h"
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
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <set>

namespace lumen {

namespace {

constexpr size_t MaxUndo = 200;
constexpr int IdRole = Qt::UserRole + 1;
constexpr int JointRole = Qt::UserRole + 2;   // joint items: the joint id; the "Joints" item: -1
constexpr int JointsHeaderId = -1;            // the "Joints" item's IdRole (for collapsed state)
constexpr const char* ClipboardMime = "application/x-lumen2d-entities";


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

QIcon iconFor(const Entity& e) { return entityIcon(e); }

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
    if (Project::loadFromFolder(projectRoot, &project, &ignored))
        applyProjectSettings(project);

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
    add("radio", "Sensor", "Add a sensor: detects what passes through it (onTouch), never blocks", &SceneDocument::addSensor);
    {
        QAction* jointAct = bar->addAction(icons::get("link"), "Joint");
        jointAct->setToolTip("Join the selected entities with a hinge, rope, spring or weld\n"
                             "(select one entity to join it to the world)");
        auto* jointMenu = new QMenu(this);
        for (auto kind : {PhysicsWorld::JointKind::Hinge, PhysicsWorld::JointKind::Rope,
                          PhysicsWorld::JointKind::Spring, PhysicsWorld::JointKind::Weld}) {
            QString label = PhysicsWorld::jointKindName(kind);
            label[0] = label[0].toUpper();
            jointMenu->addAction(label, this, [this, kind] { addJoint(kind); });
        }
        jointAct->setMenu(jointMenu);
        connect(jointAct, &QAction::triggered, this, [this] { addJoint(PhysicsWorld::JointKind::Hinge); });
        if (auto* button = qobject_cast<QToolButton*>(bar->widgetForAction(jointAct)))
            button->setPopupMode(QToolButton::MenuButtonPopup);
        m_jointAct = jointAct;
    }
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
    add("scan", "Frame", "Zoom to the selection (F), or everything if nothing is selected. Shift+F: everything", [this] { m_view->frameSelection(); });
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
        if (const int jointId = item->data(0, JointRole).toInt(); jointId != 0) {   // renaming a joint
            const int j = m_scene.jointIndex(jointId);
            const QString name = item->text(0).trimmed();
            if (j < 0 || name.isEmpty() || name == m_scene.joints[size_t(j)].name) {
                QTimer::singleShot(0, this, &SceneDocument::refreshTree);
                return;
            }
            pushUndo();
            m_scene.joints[size_t(j)].name = name;
            QTimer::singleShot(0, this, &SceneDocument::markEdited);
            return;
        }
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
    connect(m_view, &SceneView::jointClicked, this, &SceneDocument::selectJoint);
    connect(m_view, &SceneView::selectionChanged, this, [this] {
        if (!m_view->selection().isEmpty() && m_selectedJoint) {   // entities picked: the joint isn't
            m_selectedJoint = 0;
            m_view->setSelectedJoint(0);
        }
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
    m_selectedJoint = 0;
    m_view->setSelectedJoint(0);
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
    m_undo.push_back(m_scene);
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
    m_redo.push_back(m_scene);
    m_scene = m_undo.back();
    m_undo.pop_back();
    if (m_scene.jointIndex(m_selectedJoint) < 0)
        selectJoint(0);
    m_view->dropMissingFromSelection();
    m_view->update();
    markEdited();
}

void SceneDocument::redo()
{
    if (m_redo.empty())
        return;
    m_undo.push_back(m_scene);
    m_scene = m_redo.back();
    m_redo.pop_back();
    if (m_scene.jointIndex(m_selectedJoint) < 0)
        selectJoint(0);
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
    Entity e = makeEntity(EntityClass::Folder);
    e.name = uniqueName("Folder");
    addEntity(e);
}

void SceneDocument::applyProjectSettings(const Project& project)
{
    m_view->setBackground(project.background);
    m_view->setGameSize(QSize(project.windowWidth, project.windowHeight));
    m_view->setAntialiasing(project.antialiasing);
}

void SceneDocument::addSensor()
{
    Entity e = makeEntity(EntityClass::Sensor);
    e.name = uniqueName("Sensor");
    const QPointF c = m_view->viewCentre();
    e.x = std::round((c.x() - e.w / 2) / 16) * 16;
    e.y = std::round((c.y() - e.h / 2) / 16) * 16;
    addEntity(e);
}

void SceneDocument::reclassSelected(EntityClass c)
{
    const QList<int> sel = m_view->selection();
    bool changes = false;
    for (int id : sel)
        if (const int i = m_scene.indexOf(id); i >= 0 && classOf(m_scene.entities[size_t(i)]) != c)
            changes = true;
    if (!changes)
        return;
    pushUndo();
    for (int id : sel)
        if (const int i = m_scene.indexOf(id); i >= 0)
            reclass(m_scene.entities[size_t(i)], c);
    m_view->update();
    markEdited();
    emit selectionChanged();   // the Properties panel shows the new class's rows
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
    if (doomed.isEmpty()) {
        if (const int j = m_scene.jointIndex(m_selectedJoint); j >= 0) {   // just the joint
            pushUndo();
            m_scene.joints.erase(m_scene.joints.begin() + j);
            selectJoint(0);
            m_view->update();
            markEdited();
        }
        return;
    }
    pushUndo();
    const QSet<int> gone(doomed.begin(), doomed.end());
    auto& list = m_scene.entities;
    list.erase(std::remove_if(list.begin(), list.end(), [&](const Entity& e) { return gone.contains(e.id); }), list.end());
    m_scene.dropBrokenJoints();   // joints holding them go too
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

// ---------------------------------------------------------------- joints

void SceneDocument::selectJoint(int id)
{
    if (id && m_scene.jointIndex(id) < 0)
        id = 0;
    const bool changed = id != m_selectedJoint;
    m_selectedJoint = id;
    m_view->setSelectedJoint(id);
    if (id && !m_view->selection().isEmpty()) {
        m_view->setSelection({});   // emits selectionChanged (the handler keeps the joint: no entities)
    } else {
        syncTreeSelection();
        updateActions();
        if (changed)
            emit selectionChanged();
    }
}

void SceneDocument::addJoint(PhysicsWorld::JointKind kind)
{
    QList<int> ends;
    for (int id : m_view->selection())
        if (const int i = m_scene.indexOf(id); i >= 0 && !m_scene.entities[size_t(i)].folder)
            ends.append(id);
    if (ends.isEmpty() || ends.size() > 2)
        return;
    auto centre = [this](int id) {
        const Entity& e = m_scene.entities[size_t(m_scene.indexOf(id))];
        return QPointF(e.x + e.w / 2, e.y + e.h / 2);
    };
    SceneJoint j;
    j.id = m_scene.nextJointId();
    j.kind = kind;
    j.a = ends[0];
    j.b = ends.size() > 1 ? ends[1] : 0;
    if (j.twoPoints()) {
        // Centre to centre; to the world: a point above it.
        j.anchorB = j.b ? QPointF() : centre(j.a) - QPointF(0, 128);
    } else if (j.b) {
        j.anchorA = (centre(j.b) - centre(j.a)) / 2;   // halfway between them
    }
    QString base = PhysicsWorld::jointKindName(kind);
    base[0] = base[0].toUpper();
    j.name = base;
    for (int n = 2; std::any_of(m_scene.joints.begin(), m_scene.joints.end(),
                                [&](const SceneJoint& o) { return o.name == j.name; }); ++n)
        j.name = base + QString::number(n);
    pushUndo();
    m_scene.joints.push_back(j);
    markEdited();
    selectJoint(j.id);
}

QList<PropertyGroup> SceneDocument::jointPropertyGroups()
{
    const SceneJoint j = m_scene.joints[size_t(m_scene.jointIndex(m_selectedJoint))];
    const int id = j.id;
    using Kind = PhysicsWorld::JointKind;

    // Every row edits a copy; it's kept (with an undo step) if `apply` returns no error.
    auto setter = [this, id](std::function<QString(SceneJoint&, const QString&)> apply) -> PropertySetter {
        return [this, id, apply](const QString& value, PropertyEditResult& r) {
            const int i = m_scene.jointIndex(id);
            if (i < 0) {
                r.error = "That joint has been deleted.";
                return false;
            }
            SceneJoint copy = m_scene.joints[size_t(i)];
            if (const QString error = apply(copy, value.trimmed()); !error.isEmpty()) {
                r.error = error;
                return false;
            }
            pushUndo();
            m_scene.joints[size_t(i)] = copy;
            m_view->update();
            markEdited();
            return true;
        };
    };
    auto number = [](const QString& v, double* out) {
        bool ok = false;
        *out = v.toDouble(&ok);
        return ok ? QString() : QStringLiteral("Not a number: %1").arg(v);
    };
    auto numberRow = [&](PropertyGroup& g, const QString& name, double value, std::function<void(SceneJoint&, double)> set,
                         double min = -1e9) {
        g.addEditable(name, QString::number(value), PropertyRow::Number, setter([number, set, min, name](SceneJoint& s, const QString& v) {
            double d = 0;
            if (QString e = number(v, &d); !e.isEmpty())
                return e;
            if (d < min)
                return QStringLiteral("%1 can't be less than %2").arg(name).arg(min);
            set(s, d);
            return QString();
        }));
    };
    auto boolRow = [&](PropertyGroup& g, const QString& name, bool value, std::function<void(SceneJoint&, bool)> set) {
        g.addEditable(name, value ? "true" : "false", PropertyRow::Bool, setter([set](SceneJoint& s, const QString& v) {
            set(s, v == "true");
            return QString();
        }));
    };

    // Entity choices: by name (folders can't be joined).
    QStringList names;
    for (const Entity& e : m_scene.entities)
        if (!e.folder && !names.contains(e.name))
            names << e.name;
    auto idByName = [this](const QString& name) {
        for (const Entity& e : m_scene.entities)
            if (!e.folder && e.name == name)
                return e.id;
        return 0;
    };
    auto nameOf = [this](int entityId) {
        const int i = m_scene.indexOf(entityId);
        return i < 0 ? QString() : m_scene.entities[size_t(i)].name;
    };

    PropertyGroup g{"Joint", {}};
    g.addEditable("Name", j.name, PropertyRow::Text, setter([](SceneJoint& s, const QString& v) {
        if (v.isEmpty())
            return QString("The name can't be empty");
        s.name = v;
        return QString();
    }));
    QStringList kinds;
    for (Kind k : {Kind::Hinge, Kind::Rope, Kind::Spring, Kind::Weld})
        kinds << PhysicsWorld::jointKindName(k);
    g.addChoice("Kind", PhysicsWorld::jointKindName(j.kind), kinds, setter([this](SceneJoint& s, const QString& v) {
        Kind k;
        if (!PhysicsWorld::parseJointKind(v, &k))
            return QStringLiteral("Pick %1").arg("hinge, rope, spring or weld");
        const bool wasTwo = s.twoPoints();
        const QPointF pivot = m_scene.jointPointA(s);
        s.kind = k;
        if (s.twoPoints() && !wasTwo && !s.b && s.anchorB.isNull())
            s.anchorB = pivot - QPointF(0, 128);   // rope to the world: tie it above
        return QString();
    }));
    g.addChoice("Entity A", nameOf(j.a), names, setter([idByName](SceneJoint& s, const QString& v) {
        const int a = idByName(v);
        if (!a)
            return QStringLiteral("No entity called %1").arg(v);
        if (a == s.b)
            return QString("A and B must be different entities");
        s.a = a;
        return QString();
    }));
    g.addChoice("Entity B", j.b ? nameOf(j.b) : QString("(world)"), QStringList{"(world)"} + names,
                setter([this, idByName](SceneJoint& s, const QString& v) {
        const QPointF pointB = m_scene.jointPointB(s);
        if (v == "(world)") {
            s.b = 0;
            s.anchorB = pointB;   // stays where it was
            return QString();
        }
        const int b = idByName(v);
        if (!b)
            return QStringLiteral("No entity called %1").arg(v);
        if (b == s.a)
            return QString("A and B must be different entities");
        s.b = b;
        s.anchorB = QPointF();
        return QString();
    }));
    const bool two = j.twoPoints();
    numberRow(g, two ? "A offset X" : "Pivot offset X", j.anchorA.x(), [](SceneJoint& s, double d) { s.anchorA.setX(d); });
    numberRow(g, two ? "A offset Y" : "Pivot offset Y", j.anchorA.y(), [](SceneJoint& s, double d) { s.anchorA.setY(d); });
    if (two) {
        numberRow(g, j.b ? "B offset X" : "World point X", j.anchorB.x(), [](SceneJoint& s, double d) { s.anchorB.setX(d); });
        numberRow(g, j.b ? "B offset Y" : "World point Y", j.anchorB.y(), [](SceneJoint& s, double d) { s.anchorB.setY(d); });
        numberRow(g, "Length (0 = as placed)", j.length, [](SceneJoint& s, double d) { s.length = d; }, 0);
    }
    if (j.kind == Kind::Spring) {
        numberRow(g, "Stiffness (per second)", j.stiffness, [](SceneJoint& s, double d) { s.stiffness = d; }, 0);
        numberRow(g, "Damping (0..1)", j.damping, [](SceneJoint& s, double d) { s.damping = d; }, 0);
    }
    if (j.kind == Kind::Hinge) {
        boolRow(g, "Motor", j.motor, [](SceneJoint& s, bool b) { s.motor = b; });
        if (j.motor) {
            numberRow(g, "Motor speed (deg/s)", j.motorSpeed, [](SceneJoint& s, double d) { s.motorSpeed = d; });
            numberRow(g, "Max torque (0 = unstoppable)", j.maxTorque, [](SceneJoint& s, double d) { s.maxTorque = d; }, 0);
        }
        boolRow(g, "Limit angle", j.limit, [](SceneJoint& s, bool b) { s.limit = b; });
        if (j.limit) {
            numberRow(g, "Min angle", j.minAngle, [](SceneJoint& s, double d) { s.minAngle = d; });
            numberRow(g, "Max angle", j.maxAngle, [](SceneJoint& s, double d) { s.maxAngle = d; });
        }
    }
    boolRow(g, "Collide", j.collide, [](SceneJoint& s, bool b) { s.collide = b; });
    g.add("In scripts", QStringLiteral("Joint.find(\"%1\")").arg(j.name));
    g.add("Note", "Both entities need Physics, Solid or Anchored in the game");
    return {g};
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
    // Joints, after the entities.
    if (!m_scene.joints.empty()) {
        auto* header = new QTreeWidgetItem(m_tree);
        header->setText(0, QStringLiteral("Joints (%1)").arg(m_scene.joints.size()));
        header->setIcon(0, icons::get("link"));
        header->setData(0, IdRole, JointsHeaderId);
        header->setData(0, JointRole, -1);
        header->setFlags(Qt::ItemIsEnabled);
        header->setToolTip(0, "Hinges, ropes, springs and welds in this scene. Select one to edit it.");
        items.insert(JointsHeaderId, header);
        for (const SceneJoint& j : m_scene.joints) {
            auto* item = new QTreeWidgetItem(header);
            QString kind = PhysicsWorld::jointKindName(j.kind);
            const int ia = m_scene.indexOf(j.a), ib = m_scene.indexOf(j.b);
            const QString a = ia < 0 ? QString("?") : m_scene.entities[size_t(ia)].name;
            const QString b = j.b == 0 ? QString("world") : ib < 0 ? QString("?") : m_scene.entities[size_t(ib)].name;
            item->setText(0, j.name);
            item->setToolTip(0, QStringLiteral("%1: %2 - %3. In scripts: Joint.find(\"%4\")").arg(kind, a, b, j.name));
            item->setIcon(0, icons::get("link"));
            item->setData(0, JointRole, j.id);
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable);
        }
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
        const int jointId = (*it)->data(0, JointRole).toInt();
        if (jointId != 0) {
            const bool on = jointId > 0 && jointId == m_selectedJoint;
            if ((*it)->isSelected() != on)
                (*it)->setSelected(on);
            if (on)
                current = *it;
            continue;
        }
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
    // A joint clicked: it alone is selected.
    if (QTreeWidgetItem* cur = m_tree->currentItem(); cur && cur->isSelected() && cur->data(0, JointRole).toInt() > 0) {
        selectJoint(cur->data(0, JointRole).toInt());
        return;
    }
    QList<int> ids;
    for (QTreeWidgetItemIterator it(m_tree, QTreeWidgetItemIterator::Selected); *it; ++it)
        if ((*it)->data(0, JointRole).toInt() == 0)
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
    addMenu->addAction(classIcon(EntityClass::Sensor), "Sensor", this, &SceneDocument::addSensor);
    {
        QMenu* jointMenu = menu.addMenu(icons::get("link"), "Add Joint");
        for (auto kind : {PhysicsWorld::JointKind::Hinge, PhysicsWorld::JointKind::Rope,
                          PhysicsWorld::JointKind::Spring, PhysicsWorld::JointKind::Weld}) {
            QString label = PhysicsWorld::jointKindName(kind);
            label[0] = label[0].toUpper();
            jointMenu->addAction(label, this, [this, kind] { addJoint(kind); });
        }
        jointMenu->setEnabled(m_jointAct->isEnabled());
    }
    if (hasSel) {
        // Like Roblox's "Change class": keeps everything else about it.
        QMenu* classMenu = menu.addMenu(icons::get("class"), "Change Class");
        QSet<int> current;
        for (int id : m_view->selection())
            if (const int i = m_scene.indexOf(id); i >= 0)
                current.insert(int(classOf(m_scene.entities[size_t(i)])));
        for (EntityClass c : {EntityClass::Entity, EntityClass::Folder, EntityClass::Sensor}) {
            QAction* a = classMenu->addAction(classIcon(c), className(c), this, [this, c] { reclassSelected(c); });
            a->setToolTip(classDescription(c));
            a->setCheckable(true);
            a->setChecked(current.size() == 1 && current.contains(int(c)));
        }
        classMenu->setToolTipsVisible(true);
    }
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
    menu.addAction(icons::get("scan"), hasSel ? "Frame Selection\tF" : "Frame All\tF", m_view, &SceneView::frameSelection);
    if (hasSel)
        menu.addAction("Frame All\tShift+F", m_view, &SceneView::frameAll);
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
    m_deleteAct->setEnabled(hasSel || m_scene.jointIndex(m_selectedJoint) >= 0);
    int joinable = 0;
    for (int id : sel)
        if (const int i = m_scene.indexOf(id); i >= 0 && !m_scene.entities[size_t(i)].folder)
            ++joinable;
    m_jointAct->setEnabled(joinable == 1 || joinable == 2);
    m_groupAct->setEnabled(hasSel);
    m_ungroupAct->setEnabled(anyFolder);
    m_rotateAct->setEnabled(hasSel);
    m_undoAct->setEnabled(canUndo());
    m_redoAct->setEnabled(canRedo());
}

QString SceneDocument::selectionTitle() const
{
    const QList<int>& sel = m_view->selection();
    if (sel.isEmpty())
        if (const int j = m_scene.jointIndex(m_selectedJoint); j >= 0)
            return m_scene.joints[size_t(j)].name;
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

    if (sel.isEmpty() && m_scene.jointIndex(m_selectedJoint) >= 0)
        return jointPropertyGroups();
    if (sel.isEmpty()) {
        PropertyGroup g{"Scene", {}};
        g.add("File", QFileInfo(m_path).fileName());
        g.add("Entities", QString::number(m_scene.entities.size()));
        if (!m_scene.joints.empty())
            g.add("Joints", QString::number(m_scene.joints.size()));
        g.add("Use in a script", QStringLiteral("world.loadScene(\"%1\")").arg(QDir(m_root).relativeFilePath(m_path)));
        g.add("Tip", "Click an entity to edit it here (Ctrl+click: several)");
        return {g};
    }

    // Every edit changes all of `ids` with one undo step.
    auto sourceFor = [this](const QList<int>& ids) {
        EntityRowsSource src;
        for (int id : ids)
            src.entities << &m_scene.entities[size_t(m_scene.indexOf(id))];
        src.projectRoot = m_root;
        src.where = EntityProperty::Editor;
        src.edit = [this, ids](const std::function<bool(Entity&, PropertyEditResult&)>& apply, PropertyEditResult& result) {
            const std::vector<Entity> before = m_scene.entities;
            pushUndo();
            for (int id : ids) {
                const int i = m_scene.indexOf(id);
                if (i >= 0 && !apply(m_scene.entities[size_t(i)], result)) {
                    m_scene.entities = before;
                    m_undo.pop_back();
                    return false;
                }
            }
            m_view->update();
            markEdited();
            return true;
        };
        src.parentName = [this](const Entity& e) {
            const int parent = m_scene.indexOf(e.parent);
            return parent < 0 ? QString("(none)") : m_scene.entities[size_t(parent)].name;
        };
        return src;
    };

    if (ents.isEmpty()) {   // only folders
        QList<PropertyGroup> groups = entityPropertyRows(sourceFor(folders));
        PropertyGroup& g = groups.first();
        int inside = 0;
        for (int id : m_view->selectionWithDescendants())
            inside += !folders.contains(id);
        g.add("Contains", QStringLiteral("%1 entities").arg(inside));
        g.add("In scripts", folders.size() == 1
                                ? QStringLiteral("world.find(\"%1\"):getChildren()").arg(m_scene.entities[size_t(m_scene.indexOf(folders.first()))].name)
                                : QString("entity:getChildren()"));
        g.add("Tip", "Drag entities onto it in the tree, or select some and press Ctrl+G");
        return groups;
    }
    // Rows come from the shared property table, like the Live Explorer's.
    return entityPropertyRows(sourceFor(ents));
}

} // namespace lumen
