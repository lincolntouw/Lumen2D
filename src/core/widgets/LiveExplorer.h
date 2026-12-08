#pragma once
// LiveExplorer: the entities of a running game, as a tree (children under
// their parent), and the selected entity's properties, live. Properties can be
// edited while the game runs: double-click a value (or tick a checkbox) and
// the game uses it from the next frame. The selection is outlined in the game.
//
// Used in two places: the player's Ctrl+2 window (demo builds and "Run in
// Player") and Studio's "Live Explorer" dock while playing.

#include <QWidget>

#include <functional>
#include <vector>

class QCheckBox;
class QLabel;
class QLineEdit;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace lumen {

class GameSession;
struct Entity;

class LiveExplorer : public QWidget
{
    Q_OBJECT
public:
    explicit LiveExplorer(GameSession* session, QWidget* parent = nullptr);

    // One editable (or read-only) property row.
    struct Property
    {
        enum Type { ReadOnly, Text, Number, Integer, Bool, Color };
        QString group;
        QString name;
        Type type = ReadOnly;
        std::function<QString(const Entity&)> get;
        // Returns an error message, or empty on success.
        std::function<QString(Entity&, const QString&)> set;
    };

protected:
    void showEvent(QShowEvent*) override;
    void hideEvent(QHideEvent*) override;

private:
    void refresh();
    void rebuildTree();
    void buildProperties();
    void updatePropertyValues();
    int selectedId() const;
    void select(int id);
    void onPropertyChanged(QTreeWidgetItem* item, int column);
    void onPropertyDoubleClicked(QTreeWidgetItem* item, int column);
    void apply(int propertyIndex, const QString& value);
    void destroySelected();
    void updateButtons();

    GameSession* m_session;
    QLineEdit* m_filter;
    QLabel* m_count;
    QTreeWidget* m_entities;
    QTreeWidget* m_properties;
    QLabel* m_status;
    QToolButton* m_pause;
    QToolButton* m_destroy;
    class QTimer* m_timer;

    std::vector<Property> m_props;
    std::vector<std::pair<int, int>> m_structure;   // (id, parent) of every entity, to spot changes
    int m_propsFor = 0;                             // entity the property rows were built for
    bool m_updating = false;
};

} // namespace lumen
