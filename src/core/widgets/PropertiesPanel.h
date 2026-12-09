#pragma once
// PropertiesPanel: shows the properties of whatever is selected, grouped
// Studio-style. Two sources:
//   showPath(file)          a file/folder from the Explorer (setPathProvider; the
//                           editor uses PropertyProviders)
//   showCustom(title, fn)   anything else, e.g. the entity selected in a scene;
//                           fn builds the groups and is called again after edits
// Editable rows: double-click the value (text / numbers / colours) or tick the
// checkbox (true/false). File-path rows can also be filled by clicking their
// pick button and then a file in the Explorer, or by dragging a file onto them.

#include "core/widgets/PropertyRows.h"

#include <QWidget>
#include <functional>

class QLabel;
class QTreeWidget;
class QTreeWidgetItem;

namespace lumen {

struct Project;

class PropertiesPanel : public QWidget
{
    Q_OBJECT
public:
    explicit PropertiesPanel(QWidget* parent = nullptr);

    void setProject(const Project* project) { m_project = project; }
    // What showPath shows for a file (the editor: propertiesFor in PropertyProviders).
    using PathProvider = std::function<QList<PropertyGroup>(const QString& path, const Project* project)>;
    void setPathProvider(PathProvider provider) { m_pathProvider = std::move(provider); }
    // Hides the "pick a file in the Explorer" buttons on path rows (no Explorer around).
    void setPickingEnabled(bool on) { m_pickingEnabled = on; }
    bool pickingEnabled() const { return m_pickingEnabled; }
    const PropertyRow* rowFor(const QTreeWidgetItem* item) const;
    int rowIndex(const QTreeWidgetItem* item) const;      // -1 if none

    // File-path rows
    QStringList projectFiles(const QStringList& extensions) const;   // relative paths, for completion
    void togglePick(int rowIndex);        // the pick button: wait for a click in the Explorer
    int pickingRow() const { return m_pickIndex; }

    using GroupProvider = std::function<QList<PropertyGroup>()>;
    void showCustom(const QString& title, GroupProvider provider);
    void clearCustom() { if (m_custom) showPath(m_path); }   // back to the Explorer selection
    bool showingCustom() const { return bool(m_custom); }
    // Asks the custom provider again and updates the values in place (no
    // flicker, the row being edited is left alone). Rebuilds if the rows
    // themselves changed. For live data (the Live Explorer).
    void updateValues();

public slots:
    void showPath(const QString& path);   // empty => clear
    void refresh();
    // The Explorer selection changed: fills the row being picked, else shows the file.
    void explorerSelectionChanged(const QString& path);

signals:
    void fileRenamed(const QString& oldPath, const QString& newPath);
    void projectSettingsChanged();

private:
    void onItemChanged(QTreeWidgetItem* item, int column);
    void onItemDoubleClicked(QTreeWidgetItem* item, int column);
    void commit(const PropertyRow& row, const QString& value);
    void populate(const QList<PropertyGroup>& groups);
    bool eventFilter(QObject* obj, QEvent* event) override;   // Esc while picking, drops
    void endPick(bool refreshView);
    // Relative project path for `path` if it fits `row`, else empty + *why.
    QString acceptablePath(const PropertyRow& row, const QString& path, QString* why = nullptr) const;

    const Project* m_project = nullptr;
    PathProvider m_pathProvider;
    bool m_pickingEnabled = true;
    QString m_path;                // last Explorer selection
    GroupProvider m_custom;        // set while showing custom content
    QString m_customTitle;
    QList<PropertyRow> m_rows;   // flattened; items store their index
    bool m_populating = false;
    int m_pickIndex = -1;          // row waiting for an Explorer click, or -1
    QLabel* m_header;
    QTreeWidget* m_tree;
};

} // namespace lumen
