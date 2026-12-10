#pragma once
// SceneDocument: a .scene file open in a center tab - a toolbar, the scene's
// entities as a tree, and the SceneView canvas. The selected entities'
// properties show in the Properties panel (propertyGroups()), where they can
// be edited (several at once, too). Has its own undo/redo (Edit > Undo while
// the tab is active).
//
// Hierarchy: any entity can hold children; folders only hold children. Drag
// entities in the tree to re-parent or re-order them. Moving, rotating,
// copying or deleting an entity in the editor takes its children along.
//
//   Ctrl+C / Ctrl+X / Ctrl+V   copy / cut / paste (also between scenes)
//   Ctrl+D                     duplicate
//   Ctrl+G / Ctrl+Shift+G      group into a folder / ungroup
//   Ctrl+R / Ctrl+Shift+R      rotate 90 degrees clockwise / anticlockwise
//   Ctrl+A                     select everything
//
// Joints: select one or two entities, then Joint (toolbar) or Add Joint
// (right-click) makes a hinge / rope / spring / weld between them (or to the
// world). They're listed under "Joints" in the tree; select one there or by
// its marker in the canvas to edit it in the Properties panel or drag its
// handles. Joint.find("Name") gets it in scripts.
//
// Scenes are spawned in the game with world.loadScene("scenes/level.scene"),
// or automatically via "scene" in project.lumen.

#include "EditorDocument.h"
#include "PropertyProviders.h"

#include "core/EntityClass.h"
#include "core/Scene.h"

#include <vector>

class QAction;
class QTreeWidget;
class QTreeWidgetItem;

namespace lumen {

class SceneView;
struct Project;

class SceneDocument : public EditorDocument
{
    Q_OBJECT
public:
    SceneDocument(const QString& filePath, const QString& projectRoot, QWidget* parent = nullptr);

    // EditorDocument
    QString filePath() const override { return m_path; }
    void setFilePath(const QString& path) override;
    bool isModified() const override { return m_revision != m_savedRevision; }
    bool load(QString* error = nullptr) override;
    bool save(QString* error = nullptr) override;
    bool saveAs(const QString& newPath, QString* error = nullptr) override;
    QString saveFilter() const override { return "Scenes (*.scene)"; }

    // Properties panel content for the current selection (or the scene).
    QList<PropertyGroup> propertyGroups();
    QString selectionTitle() const;

    bool canUndo() const { return !m_undo.empty(); }
    bool canRedo() const { return !m_redo.empty(); }

public slots:
    void undo();
    void redo();
    void addBox();
    void addText();
    void addImage(const QString& relativePath = {}, const QPointF& at = {});
    void addFolder();
    void addSensor();
    void applyProjectSettings(const Project& project);   // background, game size, antialiasing
    const Scene& scene() const { return m_scene; }
    void reclassSelected(EntityClass c);   // "Change Class"
    void duplicateSelected();
    void deleteSelected();
    void cut();
    void copy();
    void paste();
    void selectAll();
    void groupSelected();
    void ungroupSelected();
    void rotateSelected(double degrees);
    void addJoint(PhysicsWorld::JointKind kind);   // between the selected entities (one: to the world)
    void selectJoint(int id);                      // 0 = none
    int selectedJoint() const { return m_selectedJoint; }

signals:
    void selectionChanged();

private:
    void pushUndo();                  // call BEFORE changing m_scene
    void markEdited();                // call AFTER changing m_scene
    void addEntity(Entity e);
    QString uniqueName(const QString& base) const;
    void refreshTree();
    void syncTreeSelection();
    void treeSelectionChanged();
    void treeDropped();               // read parents / order back from the tree
    void showContextMenu(const QPoint& globalPos);
    void updateActions();
    int targetParent() const;         // where new entities go: a selected folder, else top level
    QList<int> topLevelSelection() const;   // selected ids whose ancestors aren't selected
    // Inserts copies of `source` with new ids and names. Entities whose parent
    // isn't in `source` go under `topParent` (-1: keep their own parent).
    QList<int> insertCopies(std::vector<Entity> source, const QPointF& offset, int topParent);

    QString m_path;
    QString m_root;
    Scene m_scene;
    SceneView* m_view;
    QTreeWidget* m_tree;
    std::vector<Scene> m_undo, m_redo;
    int m_selectedJoint = 0;          // a joint selected in the tree / canvas (then no entities are)
    QList<PropertyGroup> jointPropertyGroups();
    int m_revision = 0, m_savedRevision = 0;
    bool m_updatingTree = false;
    int m_pasteCount = 0;             // pastes since the last copy: each one lands a bit further along
    QAction* m_undoAct;
    QAction* m_redoAct;
    QAction* m_duplicateAct;
    QAction* m_deleteAct;
    QAction* m_groupAct;
    QAction* m_ungroupAct;
    QAction* m_rotateAct;
    QAction* m_jointAct = nullptr;
};

} // namespace lumen
