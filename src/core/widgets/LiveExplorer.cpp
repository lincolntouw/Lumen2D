#include "core/widgets/LiveExplorer.h"

#include "core/EntityProperties.h"
#include "core/GameSession.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QColorDialog>
#include <QHBoxLayout>
#include <QHash>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QSplitter>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <cstring>
#include <set>

namespace lumen {

namespace {

constexpr int IdRole = Qt::UserRole + 1;     // entity tree: entity id
constexpr int PropRole = Qt::UserRole + 2;   // property tree: index into m_props, -1 = group

// 120.50 -> "120.5", 3.00 -> "3": short, but never hides a real fraction.
QString fmt(double v)
{
    QString s = QString::number(v, 'f', 2);
    if (s.contains('.')) {
        while (s.endsWith('0')) s.chop(1);
        if (s.endsWith('.')) s.chop(1);
    }
    return s == "-0" ? "0" : s;
}


QString kindOf(const Entity& e)
{
    if (e.folder) return "Folder";
    if (e.anchored) return "Anchored";
    if (e.physics) return e.solid ? "Physics" : "Physics (ghost)";
    if (e.solid) return "Solid";
    return "";
}

QIcon swatch(const QColor& c)
{
    QPixmap pm(12, 12);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.fillRect(QRect(0, 0, 12, 12), QColor(128, 128, 128));
    p.fillRect(QRect(1, 1, 10, 10), c);
    return QIcon(pm);
}

using P = LiveExplorer::Property;

// The rows: the shared entity property table (core/EntityProperties.cpp),
// plus a few read-only facts.
std::vector<P> entityProperties(GameSession* session)
{
    std::vector<P> out;
    auto addReadOnly = [&](const QString& group, const QString& name, std::function<QString(const Entity&)> get) {
        out.push_back({group, name, P::ReadOnly, std::move(get), {}});
    };
    for (const EntityProperty& prop : lumen::entityProperties()) {
        if (!prop.in(EntityProperty::Live))
            continue;
        const EntityProperty* p = &prop;   // the table lives forever
        P::Type type = P::Text;
        switch (p->type) {
        case EntityProperty::Number:  type = P::Number; break;
        case EntityProperty::Integer: type = P::Integer; break;
        case EntityProperty::Bool:    type = P::Bool; break;
        case EntityProperty::Color:   type = P::Color; break;
        default:                      type = P::Text; break;
        }
        // Numbers change every frame here: two decimals is plenty.
        auto get = p->type == EntityProperty::Number
                       ? std::function<QString(const Entity&)>([p](const Entity& e) { return fmt(e.*(p->number)); })
                       : std::function<QString(const Entity&)>([p](const Entity& e) { return p->toText(e); });
        out.push_back({p->group, p->key, type, get, [p](Entity& e, const QString& v) { return p->fromText(e, v); }});

        if (std::strcmp(p->key, "name") == 0) {
            addReadOnly("Entity", "id", [](const Entity& e) { return QString::number(e.id); });
            addReadOnly("Entity", "parent", [session](const Entity& e) {
                const Entity* parent = e.parent ? session->world().find(e.parent) : nullptr;
                return parent ? QStringLiteral("%1 (#%2)").arg(parent->name).arg(parent->id) : QString("(none)");
            });
        }
    }
    addReadOnly("Physics", "onGround", [](const Entity& e) { return QString(e.onGround ? "true" : "false"); });
    return out;
}

} // namespace

LiveExplorer::LiveExplorer(GameSession* session, QWidget* parent)
    : QWidget(parent)
    , m_session(session)
    , m_filter(new QLineEdit)
    , m_count(new QLabel)
    , m_entities(new QTreeWidget)
    , m_properties(new QTreeWidget)
    , m_status(new QLabel)
    , m_pause(new QToolButton)
    , m_destroy(new QToolButton)
    , m_timer(new QTimer(this))
{
    setWindowTitle("Live Explorer");
    resize(340, 560);
    m_props = entityProperties(session);

    m_filter->setPlaceholderText("Filter entities");
    m_filter->setClearButtonEnabled(true);
    m_count->setObjectName("DimLabel");
    m_pause->setText("Pause");
    m_pause->setToolTip("Pause / resume the game (edits still apply while paused)");
    m_pause->setAutoRaise(true);
    m_destroy->setText("Destroy");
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

    m_properties->setHeaderLabels({"Property", "Value"});
    m_properties->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_properties->setIndentation(10);
    m_properties->setUniformRowHeights(true);
    m_properties->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);

    m_status->setWordWrap(true);
    m_status->setContentsMargins(6, 2, 6, 4);
    m_status->setText("Double-click a value to change it while the game runs.");
    m_status->setObjectName("DimLabel");

    auto* lower = new QWidget;
    auto* lowerLayout = new QVBoxLayout(lower);
    lowerLayout->setContentsMargins(0, 0, 0, 0);
    lowerLayout->setSpacing(0);
    lowerLayout->addWidget(m_properties);
    lowerLayout->addWidget(m_status);

    auto* split = new QSplitter(Qt::Vertical);
    split->addWidget(m_entities);
    split->addWidget(lower);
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
        buildProperties();
        updateButtons();
    });
    connect(m_properties, &QTreeWidget::itemChanged, this, &LiveExplorer::onPropertyChanged);
    connect(m_properties, &QTreeWidget::itemDoubleClicked, this, &LiveExplorer::onPropertyDoubleClicked);
    connect(m_pause, &QToolButton::clicked, this, [this] {
        m_session->setPaused(!m_session->isPaused());
        updateButtons();
    });
    connect(m_destroy, &QToolButton::clicked, this, &LiveExplorer::destroySelected);
    connect(session, &GameSession::started, this, [this] { m_structure.clear(); m_entities->clear(); buildProperties(); });
    connect(session, &GameSession::stopped, this, [this] { m_session->highlightedEntity = 0; updateButtons(); });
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

void LiveExplorer::select(int id)
{
    for (QTreeWidgetItemIterator it(m_entities); *it; ++it)
        if ((*it)->data(0, IdRole).toInt() == id) {
            m_entities->setCurrentItem(*it);
            return;
        }
}

// ---------------------------------------------------------------- entity tree

void LiveExplorer::refresh()
{
    const GameWorld& world = m_session->world();
    std::vector<std::pair<int, int>> structure;
    structure.reserve(world.entities().size());
    for (const auto& [id, e] : world.entities())
        structure.emplace_back(id, e.parent);
    if (structure != m_structure) {
        m_structure = std::move(structure);
        rebuildTree();
    }

    // Names and kinds change without the tree changing shape.
    for (QTreeWidgetItemIterator it(m_entities); *it; ++it) {
        const Entity* e = m_session->world().find((*it)->data(0, IdRole).toInt());
        if (!e)
            continue;
        if ((*it)->text(0) != e->name) (*it)->setText(0, e->name);
        const QString kind = kindOf(*e);
        if ((*it)->text(1) != kind) (*it)->setText(1, kind);
        const QBrush fg = e->visible || e->folder ? QBrush() : QBrush(QColor(128, 128, 128));
        if ((*it)->foreground(0) != fg) (*it)->setForeground(0, fg);
    }
    m_count->setText(QStringLiteral("%1").arg(world.entities().size()));
    m_count->setToolTip(QStringLiteral("%1 entities").arg(world.entities().size()));

    if (m_propsFor && !world.entities().count(m_propsFor))
        buildProperties();   // the shown entity was destroyed
    else
        updatePropertyValues();
    updateButtons();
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

    // Remember which entities were collapsed (expanded is the default).
    std::set<int> collapsed;
    for (QTreeWidgetItemIterator it(m_entities); *it; ++it)
        if ((*it)->childCount() && !(*it)->isExpanded())
            collapsed.insert((*it)->data(0, IdRole).toInt());

    const QSignalBlocker block(m_entities);
    m_entities->clear();
    QHash<int, QTreeWidgetItem*> items;
    std::function<void(int, QTreeWidgetItem*)> add = [&](int parent, QTreeWidgetItem* parentItem) {
        for (const Entity* e : parent ? world.children(parent) : std::vector<const Entity*>{}) {
            if (!shown.count(e->id) || items.contains(e->id)) continue;
            auto* item = parentItem ? new QTreeWidgetItem(parentItem, {e->name, kindOf(*e)})
                                    : new QTreeWidgetItem(m_entities, {e->name, kindOf(*e)});
            item->setData(0, IdRole, e->id);
            items.insert(e->id, item);
            add(e->id, item);
        }
    };
    // Top level: no parent, or a parent that no longer exists.
    for (const auto& [id, e] : world.entities()) {
        if (!shown.count(id) || (e.parent && world.entities().count(e.parent)))
            continue;
        auto* item = new QTreeWidgetItem(m_entities, {e.name, kindOf(e)});
        item->setData(0, IdRole, id);
        items.insert(id, item);
        add(id, item);
    }
    m_entities->expandAll();
    for (int id : collapsed)
        if (QTreeWidgetItem* item = items.value(id))
            item->setExpanded(false);
    if (QTreeWidgetItem* item = items.value(selected))
        m_entities->setCurrentItem(item);
    m_session->highlightedEntity = selectedId();
    if (selectedId() != m_propsFor)
        buildProperties();
}

void LiveExplorer::destroySelected()
{
    if (const int id = selectedId()) {
        m_session->world().destroy(id);
        m_status->setText("Destroyed (with its children).");
        refresh();
    }
}

void LiveExplorer::updateButtons()
{
    const bool running = m_session->isRunning();
    m_pause->setEnabled(running);
    m_pause->setText(m_session->isPaused() ? "Resume" : "Pause");
    m_destroy->setEnabled(running && selectedId() && m_session->world().find(selectedId()));
}

// ---------------------------------------------------------------- properties

void LiveExplorer::buildProperties()
{
    const QSignalBlocker block(m_properties);
    m_properties->clear();
    m_propsFor = 0;
    const Entity* e = m_session->world().find(selectedId());
    if (!e)
        return;
    m_propsFor = e->id;

    QHash<QString, QTreeWidgetItem*> groups;
    for (int i = 0; i < int(m_props.size()); ++i) {
        const Property& prop = m_props[size_t(i)];
        QTreeWidgetItem*& group = groups[prop.group];
        if (!group) {
            group = new QTreeWidgetItem(m_properties, {prop.group});
            group->setData(0, PropRole, -1);
            group->setFirstColumnSpanned(true);
            group->setFlags(Qt::ItemIsEnabled);
            QFont f = group->font(0);
            f.setBold(true);
            group->setFont(0, f);
        }
        auto* item = new QTreeWidgetItem(group, {prop.name});
        item->setData(0, PropRole, i);
        Qt::ItemFlags flags = Qt::ItemIsEnabled | Qt::ItemIsSelectable;
        if (prop.type == Property::Bool)
            flags |= Qt::ItemIsUserCheckable;
        else if (prop.type != Property::ReadOnly && prop.type != Property::Color)
            flags |= Qt::ItemIsEditable;
        item->setFlags(flags);
        if (prop.type == Property::ReadOnly)
            item->setForeground(1, QColor(140, 140, 140));
        if (prop.type == Property::Color)
            item->setToolTip(1, "Double-click to pick a colour");
    }
    m_properties->expandAll();
    updatePropertyValues();
}

void LiveExplorer::updatePropertyValues()
{
    const Entity* e = m_session->world().find(m_propsFor);
    if (!e)
        return;
    // A value being typed in: its editor has the focus, inside the tree.
    const QWidget* focus = QApplication::focusWidget();
    const bool editing = focus && m_properties->viewport()->isAncestorOf(focus);
    const QTreeWidgetItem* editingItem = editing ? m_properties->currentItem() : nullptr;

    m_updating = true;
    for (QTreeWidgetItemIterator it(m_properties); *it; ++it) {
        QTreeWidgetItem* item = *it;
        const int i = item->data(0, PropRole).toInt();
        if (i < 0 || item == editingItem)
            continue;
        const Property& prop = m_props[size_t(i)];
        const QString value = prop.get(*e);
        if (prop.type == Property::Bool) {
            const Qt::CheckState state = value == "true" ? Qt::Checked : Qt::Unchecked;
            if (item->data(1, Qt::CheckStateRole).isNull() || item->checkState(1) != state)
                item->setCheckState(1, state);
        } else if (item->text(1) != value) {
            item->setText(1, value);
            if (prop.type == Property::Color)
                item->setIcon(1, swatch(QColor(value)));
        }
    }
    m_updating = false;
}

void LiveExplorer::onPropertyChanged(QTreeWidgetItem* item, int column)
{
    if (m_updating || column != 1)
        return;
    const int i = item->data(0, PropRole).toInt();
    if (i < 0)
        return;
    const Property& prop = m_props[size_t(i)];
    apply(i, prop.type == Property::Bool ? (item->checkState(1) == Qt::Checked ? "true" : "false") : item->text(1));
}

void LiveExplorer::onPropertyDoubleClicked(QTreeWidgetItem* item, int)
{
    const int i = item->data(0, PropRole).toInt();
    if (i < 0 || m_props[size_t(i)].type != Property::Color)
        return;
    const Entity* e = m_session->world().find(m_propsFor);
    if (!e)
        return;
    const QColor picked = QColorDialog::getColor(e->color, this, "Colour", QColorDialog::ShowAlphaChannel);
    if (picked.isValid())
        apply(i, colorToText(picked));
}

void LiveExplorer::apply(int propertyIndex, const QString& value)
{
    Entity* e = m_session->world().find(m_propsFor);
    if (!e) {
        m_status->setText("That entity has been destroyed.");
        return;
    }
    const Property& prop = m_props[size_t(propertyIndex)];
    const QString error = prop.set(*e, value);
    if (error.isEmpty()) {
        m_status->setStyleSheet({});
        m_status->setText(QStringLiteral("%1.%2 = %3").arg(e->name, prop.name, prop.get(*e)));
    } else {
        m_status->setStyleSheet("color: #ef5350;");
        m_status->setText(error);
    }
    updatePropertyValues();   // shows the real value (also after an error)
    refresh();
}

} // namespace lumen
