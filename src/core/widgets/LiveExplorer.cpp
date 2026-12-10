#include "core/widgets/LiveExplorer.h"

#include "core/EntityClass.h"
#include "core/EntityPropertyRows.h"
#include "core/GameSession.h"
#include "core/Icons.h"
#include "core/PhysicsWorld.h"
#include "core/widgets/PropertiesPanel.h"

#include <QAction>
#include <QHBoxLayout>
#include <QHash>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QSplitter>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <functional>
#include <set>

namespace lumen {

namespace {

constexpr int IdRole = Qt::UserRole + 1;   // entity tree: entity id
constexpr int JointRole = Qt::UserRole + 2; // joint items: the joint handle (the "Joints" item: -1)
constexpr int JointsHeaderKey = -1;         // m_expanded key for the "Joints" item

QString jointEnd(const GameWorld& world, int id)
{
    if (id == 0)
        return QStringLiteral("(world)");
    const Entity* e = const_cast<GameWorld&>(world).find(id);
    return e ? e->name : QStringLiteral("(gone)");
}

QString jointLabel(const GameWorld& world, const PhysicsWorld::JointInfo& j)
{
    QString kind = PhysicsWorld::jointKindName(j.kind);
    kind[0] = kind[0].toUpper();
    const QString ends = QStringLiteral("%1 - %2").arg(jointEnd(world, j.a), jointEnd(world, j.b));
    return j.name.isEmpty() ? QStringLiteral("%1: %2").arg(kind, ends) : QStringLiteral("%1 (%2: %3)").arg(j.name, kind, ends);
}

// The "Kind" column: the class, or how physics treats it.
QString kindOf(const Entity& e)
{
    if (e.folder) return "Folder";
    if (e.sensor) return "Sensor";
    if (e.anchored) return "Anchored";
    if (e.physics) return e.solid ? "Physics" : "Physics (ghost)";
    if (e.solid) return e.oneWay ? "One-way" : "Solid";
    if (e.screenSpace) return "HUD";
    return "";
}

// Something that changes the icon (cheap to compare every refresh).
QString iconKey(const Entity& e)
{
    return QStringLiteral("%1%2%3%4%5%6").arg(e.folder).arg(e.sensor).arg(e.image.isEmpty()).arg(e.text.isEmpty())
        .arg(int(e.shape)).arg(e.color.rgba());
}

} // namespace

LiveExplorer::LiveExplorer(GameSession* session, QWidget* parent)
    : QWidget(parent)
    , m_session(session)
    , m_filter(new QLineEdit)
    , m_count(new QLabel)
    , m_entities(new QTreeWidget)
    , m_properties(new PropertiesPanel)
    , m_pause(new QToolButton)
    , m_destroy(new QToolButton)
    , m_timer(new QTimer(this))
{
    setWindowTitle("Live Explorer");
    resize(360, 620);

    m_filter->setPlaceholderText("Filter entities");
    m_filter->setClearButtonEnabled(true);
    m_count->setObjectName("DimLabel");
    m_pause->setIcon(icons::get("pause"));
    m_pause->setToolTip("Pause / resume the game (edits still apply while paused)");
    m_pause->setAutoRaise(true);
    m_destroy->setIcon(icons::get("trash"));
    m_destroy->setToolTip("Destroy the selected entity and its children (Del)");
    m_destroy->setAutoRaise(true);

    auto* bar = new QHBoxLayout;
    bar->setContentsMargins(4, 4, 4, 2);
    bar->addWidget(m_filter, 1);
    bar->addWidget(m_count);
    bar->addWidget(m_pause);
    bar->addWidget(m_destroy);

    m_entities->setHeaderLabels({"Entity", "Kind"});
    m_entities->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_entities->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_entities->header()->setStretchLastSection(false);
    m_entities->setIndentation(14);
    m_entities->setUniformRowHeights(true);
    m_entities->setIconSize(QSize(16, 16));

    m_properties->setProject(&session->project());
    m_properties->setPickingEnabled(false);   // no Explorer to pick files from here

    auto* split = new QSplitter(Qt::Vertical);
    split->addWidget(m_entities);
    split->addWidget(m_properties);
    split->setStretchFactor(0, 2);
    split->setStretchFactor(1, 3);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(bar);
    layout->addWidget(split);

    auto* del = new QAction(m_entities);
    del->setShortcut(QKeySequence::Delete);
    del->setShortcutContext(Qt::WidgetShortcut);
    m_entities->addAction(del);
    connect(del, &QAction::triggered, this, &LiveExplorer::destroySelected);

    m_timer->setInterval(100);
    connect(m_timer, &QTimer::timeout, this, &LiveExplorer::refresh);
    connect(m_filter, &QLineEdit::textChanged, this, [this] { m_structure.clear(); refresh(); });
    connect(m_entities, &QTreeWidget::currentItemChanged, this, [this] {
        m_session->highlightedEntity = selectedId();
        showProperties();
        updateButtons();
    });
    auto expandKey = [](QTreeWidgetItem* item) {
        return item->data(0, JointRole).toInt() == JointsHeaderKey ? JointsHeaderKey : item->data(0, IdRole).toInt();
    };
    connect(m_entities, &QTreeWidget::itemExpanded, this, [this, expandKey](QTreeWidgetItem* item) {
        m_expanded[expandKey(item)] = true;
    });
    connect(m_entities, &QTreeWidget::itemCollapsed, this, [this, expandKey](QTreeWidgetItem* item) {
        m_expanded[expandKey(item)] = false;
    });
    connect(m_pause, &QToolButton::clicked, this, [this] {
        m_session->setPaused(!m_session->isPaused());
        updateButtons();
    });
    connect(m_destroy, &QToolButton::clicked, this, &LiveExplorer::destroySelected);
    connect(session, &GameSession::started, this, [this] {
        m_properties->setProject(&m_session->project());
        m_structure.clear();
        m_jointStructure.clear();
        m_expanded.clear();
        m_entities->clear();
        showProperties();
    });
    connect(session, &GameSession::stopped, this, [this] { m_session->highlightedEntity = 0; updateButtons(); });
    showProperties();
    updateButtons();
}

void LiveExplorer::showEvent(QShowEvent*)
{
    m_session->highlightedEntity = selectedId();
    refresh();
    m_timer->start();
}

void LiveExplorer::hideEvent(QHideEvent*)
{
    m_timer->stop();
    m_session->highlightedEntity = 0;
}

int LiveExplorer::selectedId() const
{
    const QTreeWidgetItem* item = m_entities->currentItem();
    return item ? item->data(0, IdRole).toInt() : 0;
}

int LiveExplorer::selectedJoint() const
{
    const QTreeWidgetItem* item = m_entities->currentItem();
    const int j = item ? item->data(0, JointRole).toInt() : 0;
    return j > 0 ? j : 0;
}

// ---------------------------------------------------------------- entity tree

void LiveExplorer::refresh()
{
    const GameWorld& world = m_session->world();
    std::vector<std::pair<int, int>> structure;
    structure.reserve(world.entities().size());
    for (const auto& [id, e] : world.entities())
        structure.emplace_back(id, e.parent);
    std::vector<int> joints;
    for (const PhysicsWorld::JointInfo& j : m_session->physics().listJoints())
        joints.push_back(j.handle);
    const bool jointsChanged = joints != m_jointStructure;
    if (structure != m_structure || jointsChanged) {
        const bool updated = !jointsChanged && m_filter->text().trimmed().isEmpty() && updateTree(structure);
        m_structure = std::move(structure);
        m_jointStructure = std::move(joints);
        if (!updated)
            rebuildTree();
    }
    updateVisibleRows();
    m_count->setText(QStringLiteral("   %1 ").arg(world.entities().size()));
    m_count->setToolTip(QStringLiteral("%1 entities").arg(world.entities().size()));

    if (m_propsForJoint && !m_session->physics().jointAlive(m_propsForJoint))
        showProperties();   // the shown joint broke
    else if (m_propsFor && !world.entities().count(m_propsFor))
        showProperties();   // the shown entity was destroyed
    else
        m_properties->updateValues();
    updateButtons();
}

// Names, kinds and icons change without the tree changing shape. Only the
// rows on screen: the rest catch up when they're scrolled to (next refresh).
void LiveExplorer::updateVisibleRows()
{
    const int bottom = m_entities->viewport()->height();
    for (QTreeWidgetItem* item = m_entities->itemAt(0, 0); item; item = m_entities->itemBelow(item)) {
        if (m_entities->visualItemRect(item).top() > bottom)
            break;
        if (item->data(0, JointRole).toInt() != 0)
            continue;   // joints / the Joints item
        const Entity* e = m_session->world().find(item->data(0, IdRole).toInt());
        if (!e)
            continue;
        if (item->text(0) != e->name) item->setText(0, e->name);
        const QString kind = kindOf(*e);
        if (item->text(1) != kind) item->setText(1, kind);
        const QString key = iconKey(*e);
        if (item->data(1, IdRole).toString() != key) {
            item->setData(1, IdRole, key);
            item->setIcon(0, entityIcon(*e));
        }
        const QBrush fg = e->visible || e->folder ? QBrush() : QBrush(QColor(128, 128, 128));
        if (item->foreground(0) != fg) item->setForeground(0, fg);
    }
}

QTreeWidgetItem* LiveExplorer::newItem(const Entity& e)
{
    auto* item = new QTreeWidgetItem(QStringList{e.name, kindOf(e)});
    item->setData(0, IdRole, e.id);
    item->setData(1, IdRole, iconKey(e));
    item->setIcon(0, entityIcon(e));
    item->setToolTip(0, QStringLiteral("%1 (#%2) - %3").arg(className(classOf(e))).arg(e.id).arg(classDescription(classOf(e))));
    if (!e.visible && !e.folder)
        item->setForeground(0, QBrush(QColor(128, 128, 128)));
    return item;
}

bool LiveExplorer::updateTree(const std::vector<std::pair<int, int>>& now)
{
    // What changed, by id (both lists are in id order).
    const std::vector<std::pair<int, int>>& old = m_structure;
    std::vector<int> removed;
    std::vector<std::pair<int, int>> added;
    for (size_t i = 0, j = 0; i < old.size() || j < now.size();) {
        if (j == now.size() || (i < old.size() && old[i].first < now[j].first)) {
            removed.push_back(old[i++].first);
        } else if (i == old.size() || now[j].first < old[i].first) {
            added.push_back(now[j++]);
        } else {
            if (old[i].second != now[j].second)
                return false;   // re-parented
            ++i;
            ++j;
        }
    }
    // Every row under a removed one must be going too (destroying takes the children along).
    const std::set<int> gone(removed.begin(), removed.end());
    for (int id : removed) {
        QTreeWidgetItem* item = m_items.value(id);
        if (!item)
            return false;
        for (int c = 0; c < item->childCount(); ++c)
            if (!gone.count(item->child(c)->data(0, IdRole).toInt()))
                return false;
    }

    GameWorld& world = m_session->world();
    const int selected = selectedId();
    const QSignalBlocker block(m_entities);
    std::vector<QTreeWidgetItem*> doomed;
    for (int id : removed) {
        QTreeWidgetItem* item = m_items.take(id);
        const QTreeWidgetItem* parent = item->parent();
        if (!parent || !gone.count(parent->data(0, IdRole).toInt()))
            doomed.push_back(item);   // its children go with it
    }
    if (selected && gone.count(selected))
        m_entities->setCurrentItem(nullptr);
    for (QTreeWidgetItem* item : doomed)
        delete item;

    // New rows: parents come first (lower ids). Top-level ones go above "Joints".
    QTreeWidgetItem* joints = nullptr;
    for (int i = m_entities->topLevelItemCount() - 1; i >= 0 && !joints; --i)
        if (m_entities->topLevelItem(i)->data(0, JointRole).toInt() == JointsHeaderKey)
            joints = m_entities->topLevelItem(i);
    for (const auto& [id, parent] : added) {
        const Entity* e = world.find(id);
        if (!e)
            return false;
        QTreeWidgetItem* parentItem = parent && world.find(parent) ? m_items.value(parent) : nullptr;
        if (parent && world.find(parent) && !parentItem)
            return false;   // a parent with a higher id: let the rebuild sort it out
        QTreeWidgetItem* item = newItem(*e);
        if (parentItem) {
            parentItem->addChild(item);
            if (parentItem->childCount() == 1) {   // its first child: open or closed like in rebuildTree
                const auto user = m_expanded.find(parent);
                const Entity* pe = world.find(parent);
                parentItem->setExpanded(user != m_expanded.end() ? user->second : !(pe && pe->folder));
            }
        } else if (joints) {
            m_entities->insertTopLevelItem(m_entities->indexOfTopLevelItem(joints), item);
        } else {
            m_entities->addTopLevelItem(item);
        }
        m_items.insert(id, item);
    }

    m_session->highlightedEntity = selectedId();
    if (selectedId() != m_propsFor || selectedJoint() != m_propsForJoint)
        showProperties();
    return true;
}

void LiveExplorer::rebuildTree()
{
    const GameWorld& world = m_session->world();
    const int selected = selectedId();
    const QString filter = m_filter->text().trimmed();

    // With a filter: matches, plus their ancestors so they have somewhere to sit.
    std::set<int> shown;
    for (const auto& [id, e] : world.entities()) {
        if (filter.isEmpty() || e.name.contains(filter, Qt::CaseInsensitive)) {
            for (int a = id, guard = 0; a && guard < 10000; ++guard) {
                if (!shown.insert(a).second) break;
                const Entity* ae = m_session->world().find(a);
                a = ae ? ae->parent : 0;
            }
        }
    }

    const int selectedJointHandle = selectedJoint();
    const QSignalBlocker block(m_entities);
    m_entities->clear();
    m_items.clear();
    QHash<int, QTreeWidgetItem*>& items = m_items;
    QList<QTreeWidgetItem*> topLevel;
    auto makeItem = [&](const Entity& e, QTreeWidgetItem* parentItem) {
        QTreeWidgetItem* item = newItem(e);
        if (parentItem)
            parentItem->addChild(item);
        else
            topLevel.append(item);
        items.insert(e.id, item);
        return item;
    };
    std::function<void(int, QTreeWidgetItem*)> add = [&](int parent, QTreeWidgetItem* parentItem) {
        for (const Entity* e : world.children(parent)) {
            if (!shown.count(e->id) || items.contains(e->id)) continue;
            add(e->id, makeItem(*e, parentItem));
        }
    };
    // Top level: no parent, or a parent that no longer exists.
    for (const auto& [id, e] : world.entities()) {
        if (!shown.count(id) || (e.parent && world.entities().count(e.parent)))
            continue;
        add(id, makeItem(e, nullptr));
    }
    m_entities->addTopLevelItems(topLevel);   // all at once: much faster than one by one

    // Folders start collapsed, everything else open; the user's choice sticks.
    // A filter opens everything, to show the matches.
    for (auto it = items.begin(); it != items.end(); ++it) {
        if (!it.value()->childCount())
            continue;
        const Entity* e = m_session->world().find(it.key());
        const auto user = m_expanded.find(it.key());
        const bool open = !filter.isEmpty() || (user != m_expanded.end() ? user->second : !(e && e->folder));
        it.value()->setExpanded(open);
    }

    // Joints, after the entities: "Hinge: Door - (world)".
    QTreeWidgetItem* selectedJointItem = nullptr;
    const std::vector<PhysicsWorld::JointInfo> joints = m_session->physics().listJoints();
    if (!joints.empty()) {
        auto* header = new QTreeWidgetItem(m_entities, {QStringLiteral("Joints"), QString::number(joints.size())});
        header->setData(0, JointRole, JointsHeaderKey);
        header->setIcon(0, icons::get("link"));
        header->setToolTip(0, "Every joint made with Joint.hinge / rope / spring / weld / chain");
        for (const PhysicsWorld::JointInfo& j : joints) {
            const QString label = jointLabel(world, j);
            if (!filter.isEmpty() && !label.contains(filter, Qt::CaseInsensitive))
                continue;
            auto* item = new QTreeWidgetItem(header, {label, QStringLiteral("Joint")});
            item->setData(0, JointRole, j.handle);
            item->setIcon(0, icons::get("link"));
            if (j.handle == selectedJointHandle)
                selectedJointItem = item;
        }
        const auto user = m_expanded.find(JointsHeaderKey);
        header->setExpanded(!filter.isEmpty() || (user != m_expanded.end() && user->second));   // collapsed by default
        if (!header->childCount())
            delete header;
    }

    if (selectedJointItem) {
        m_entities->setCurrentItem(selectedJointItem);
        selectedJointItem->parent()->setExpanded(true);
    } else if (QTreeWidgetItem* item = items.value(selected)) {
        m_entities->setCurrentItem(item);
        for (QTreeWidgetItem* p = item->parent(); p; p = p->parent())
            p->setExpanded(true);   // keep the selection in view
    }
    m_session->highlightedEntity = selectedId();
    if (selectedId() != m_propsFor || selectedJoint() != m_propsForJoint)
        showProperties();
}

void LiveExplorer::destroySelected()
{
    if (const int id = selectedId()) {
        m_session->world().destroy(id);
        refresh();
    }
}

void LiveExplorer::updateButtons()
{
    const bool running = m_session->isRunning();
    m_pause->setEnabled(running);
    m_pause->setIcon(icons::get(m_session->isPaused() ? "play" : "pause"));
    m_pause->setToolTip(m_session->isPaused() ? "Resume the game" : "Pause the game (edits still apply while paused)");
    m_destroy->setEnabled(running && selectedId() && m_session->world().find(selectedId()));
}

// ---------------------------------------------------------------- properties

void LiveExplorer::showJointProperties(int joint)
{
    m_propsForJoint = joint;
    GameSession* session = m_session;
    QString title = "Joint";
    for (const PhysicsWorld::JointInfo& j : session->physics().listJoints())
        if (j.handle == joint)
            title = jointLabel(session->world(), j);
    m_properties->showCustom(title, [session, joint] {
        PhysicsWorld& pw = session->physics();
        PhysicsWorld::JointInfo info;
        for (const PhysicsWorld::JointInfo& j : pw.listJoints())
            if (j.handle == joint)
                info = j;
        if (!info.handle)
            return QList<PropertyGroup>{};
        const GameWorld& world = session->world();
        PropertyGroup g{"Joint", {}};
        g.add("Kind", PhysicsWorld::jointKindName(info.kind));
        if (!info.name.isEmpty())
            g.add("Name", info.name);
        g.add("Entity A", info.a ? QStringLiteral("%1 (#%2)").arg(jointEnd(world, info.a)).arg(info.a) : jointEnd(world, 0));
        g.add("Entity B", info.b ? QStringLiteral("%1 (#%2)").arg(jointEnd(world, info.b)).arg(info.b) : jointEnd(world, 0));
        auto number = [](double v) { return QString::number(v, 'f', 1); };
        auto setter = [session, joint](bool motor) {
            return [session, joint, motor](const QString& value, PropertyEditResult& r) {
                bool ok = false;
                const double v = value.toDouble(&ok);
                if (!ok) {
                    r.error = "Not a number: " + value;
                    return false;
                }
                PhysicsWorld& pw = session->physics();
                if (!pw.jointAlive(joint)) {
                    r.error = "That joint has been destroyed.";
                    return false;
                }
                if (motor)
                    pw.setJointMotorSpeed(joint, v);
                else
                    pw.setJointLength(joint, v);
                return true;
            };
        };
        if (info.kind == PhysicsWorld::JointKind::Hinge) {
            g.add("Angle", number(pw.jointAngle(joint)));
            g.addEditable("Motor speed", number(pw.jointMotorSpeed(joint)), PropertyRow::Number, setter(true));
        } else if (info.kind == PhysicsWorld::JointKind::Rope || info.kind == PhysicsWorld::JointKind::Spring) {
            g.addEditable("Length", number(pw.jointLength(joint)), PropertyRow::Number, setter(false));
        }
        return QList<PropertyGroup>{g};
    });
}

void LiveExplorer::showProperties()
{
    m_propsFor = 0;
    m_propsForJoint = 0;
    if (const int joint = selectedJoint()) {
        showJointProperties(joint);
        return;
    }
    const Entity* e = m_session->world().find(selectedId());
    if (!e) {
        m_properties->showCustom(m_session->isRunning() ? "Nothing selected" : "Not running", [] {
            PropertyGroup g{"Live Explorer", {}};
            g.add("Tip", "Click an entity to see and change its properties while the game runs");
            return QList<PropertyGroup>{g};
        });
        return;
    }
    const int id = e->id;
    m_propsFor = id;
    GameSession* session = m_session;
    m_properties->showCustom(e->name, [session, id] {
        const Entity* e = session->world().find(id);
        if (!e)
            return QList<PropertyGroup>{};
        EntityRowsSource src;
        src.entities = {e};
        src.projectRoot = session->project().rootDir;
        src.where = EntityProperty::Live;
        src.liveNumbers = true;
        src.edit = [session, id](const std::function<bool(Entity&, PropertyEditResult&)>& apply, PropertyEditResult& r) {
            Entity* target = session->world().find(id);
            if (!target) {
                r.error = "That entity has been destroyed.";
                return false;
            }
            const Entity before = *target;
            if (!apply(*target, r)) {
                *target = before;
                return false;
            }
            return true;
        };
        src.parentName = [session](const Entity& e) {
            const Entity* parent = e.parent ? session->world().find(e.parent) : nullptr;
            return parent ? QStringLiteral("%1 (#%2)").arg(parent->name).arg(parent->id) : QString("(none)");
        };
        QList<PropertyGroup> groups = entityPropertyRows(src);
        groups.first().rows.insert(1,   // after Class
                                   PropertyRow{"Id", QString::number(e->id), PropertyRow::ReadOnly, {}});
        if (!e->folder)
            for (PropertyGroup& g : groups)
                if (g.title == "Physics")
                    g.add("On ground", e->onGround ? "true" : "false");
        return groups;
    });
}

} // namespace lumen
