#pragma once
// LiveExplorer: the entities of a running game, as a tree (children under
// their parent, folders collapsed until opened), and the selected entity's
// properties, live. The property list is Studio's Properties panel with the
// same rows as the scene editor (core/EntityPropertyRows.h): edit a value and
// the game uses it from the next frame. The selection is outlined in the game.
//
// Used in two places: the player's Ctrl+2 window (demo builds and "Run in
// Player") and Studio's "Live Explorer" dock while playing.

#include <QHash>
#include <QWidget>

#include <map>
#include <vector>

class QLabel;
class QLineEdit;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace lumen {

class GameSession;
class PropertiesPanel;
struct Entity;

class LiveExplorer : public QWidget
{
    Q_OBJECT
public:
    explicit LiveExplorer(GameSession* session, QWidget* parent = nullptr);

    // For tests.
    QTreeWidget* entityTree() const { return m_entities; }
    PropertiesPanel* properties() const { return m_properties; }
    void refreshNow() { refresh(); }

protected:
    void showEvent(QShowEvent*) override;
    void hideEvent(QHideEvent*) override;

private:
    void refresh();
    void rebuildTree();
    // Adds / removes just the rows of spawned / destroyed entities (thousands
    // of entities: a rebuild takes far too long). False if it can't (an entity
    // changed parent...): then rebuildTree.
    bool updateTree(const std::vector<std::pair<int, int>>& now);
    QTreeWidgetItem* newItem(const Entity& e);
    void updateVisibleRows();   // names / icons of the rows on screen
    void showProperties();
    int selectedId() const;      // entity id, or 0 (also for joints)
    int selectedJoint() const;   // joint handle, or 0
    void showJointProperties(int joint);
    void destroySelected();
    void updateButtons();

    GameSession* m_session;
    QLineEdit* m_filter;
    QLabel* m_count;
    QTreeWidget* m_entities;
    PropertiesPanel* m_properties;
    QToolButton* m_pause;
    QToolButton* m_destroy;
    class QTimer* m_timer;

    std::vector<std::pair<int, int>> m_structure;   // (id, parent) of every entity, to spot changes
    std::vector<int> m_jointStructure;              // joint handles, likewise
    int m_propsForJoint = 0;
    std::map<int, bool> m_expanded;                  // entities the user opened / closed
    int m_propsFor = 0;                              // entity the property rows are for
    QHash<int, QTreeWidgetItem*> m_items;            // entity id -> its row
};

} // namespace lumen
