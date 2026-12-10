#pragma once
// SceneView: the canvas of the scene editor. Draws a scene's entities exactly
// like the game does (core/EntityPainter) and lets you edit them:
//
//   click               select (topmost entity under the mouse)
//   Ctrl/Shift+click    add to / remove from the selection
//   drag on empty space select everything in the box
//   drag                move the selection (and the children of what's selected;
//                       snaps to the grid unless Alt is held)
//   drag a corner       resize one entity (works on rotated entities too)
//   drag the round handle above the selection   rotate it (15 degree steps
//                       with snap on; around the selection's centre)
//   arrow keys          nudge 1 px    (Shift: one grid step)
//   middle/right drag   pan,  wheel: zoom around the mouse
//   F                   frame the selection (everything if nothing is selected)
//   Shift+F             frame everything
// The world position under the mouse is shown in the bottom-left corner.
//   drop an image from the Explorer onto it to add an image entity
//
// Joints are drawn too (pivot circles, ropes, zigzag springs, weld squares).
// Click a joint's marker to select it; drag the selected joint's square
// handles to move where it holds on (snaps to half the grid).
//
// Folders aren't drawn and can't be clicked: select them in the scene tree.
// A selected folder is shown as a dashed box around everything in it.
//
// It edits the Scene it's given in place and tells SceneDocument via signals,
// which handles undo, saving and the Properties panel. Selection is by entity
// id (Entity::id, unique within the scene).

#include "core/Scene.h"

#include <QHash>
#include <QList>
#include <QPixmap>
#include <QWidget>

class QPainter;

class QVariantAnimation;

namespace lumen {

class SceneView : public QWidget
{
    Q_OBJECT
public:
    explicit SceneView(Scene* scene, QWidget* parent = nullptr);

    void setProjectRoot(const QString& root) { m_root = root; m_pixmaps.clear(); update(); }
    void setBackground(const QColor& c) { m_background = c; update(); }
    void setGameSize(const QSize& s) { m_gameSize = s; update(); }
    void setAntialiasing(bool on) { m_antialiasing = on; update(); }   // the project setting

    const QList<int>& selection() const { return m_selection; }   // ids, last = most recent
    void setSelection(const QList<int>& ids);
    void dropMissingFromSelection();   // after undo etc.: forget ids that are gone
    void setSelectedJoint(int id) { m_selectedJoint = id; update(); }   // SceneDocument keeps this in step
    int selectedJoint() const { return m_selectedJoint; }

    // The selection plus everything inside it (what a move/rotate affects),
    // without duplicates, in scene order.
    QList<int> selectionWithDescendants() const;

    bool snap = true;
    bool showGrid = true;
    double gridStep = 16;

    QPointF viewCentre() const;      // world point in the middle of the view
    QPointF mouseWorld() const;      // world point under the mouse (or the centre)
    void frameAll();                 // zoom/pan so every entity is visible
    void frameSelection();           // zoom/pan to the selection (or everything if none)
    void reloadImages() { m_pixmaps.clear(); update(); }

    // Rotates the selection (and its children) by `degrees` around its centre.
    void rotateSelection(double degrees);

signals:
    void selectionChanged();
    void aboutToEdit();              // before a drag/nudge changes anything (undo snapshot)
    void edited();                   // after entities changed
    void imageDropped(const QString& relativePath, const QPointF& worldPos);
    void deleteRequested();
    void contextMenuRequested(const QPoint& globalPos);
    void jointClicked(int id);

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void dragEnterEvent(QDragEnterEvent*) override;
    void dropEvent(QDropEvent*) override;
    void contextMenuEvent(QContextMenuEvent*) override;
    void leaveEvent(QEvent*) override;

private:
    enum class Drag { None, Pan, Move, Resize, Rotate, Box, JointAnchor };

    QPointF toWorld(const QPointF& screen) const { return screen / m_zoom + m_camera; }
    QPointF toScreen(const QPointF& world) const { return (world - m_camera) * m_zoom; }
    Entity* entity(int id);
    const Entity* entity(int id) const;
    // paintEvent, in layers
    void paintEntities(QPainter& p);
    void paintSelection(QPainter& p);
    void paintHandles(QPainter& p);
    void paintJoints(QPainter& p);
    // A joint marker under the mouse: its id, and which end (0 = A, 1 = B). 0 if none.
    int jointAt(const QPointF& screen, int* end) const;
    void dragJointAnchor(const QPointF& world, bool snapOn);
    void paintOverlay(QPainter& p);
    // mouseMoveEvent, per kind of drag
    void dragMove(const QPointF& world, bool snapOn);
    void dragRotate(const QPointF& world, bool snapOn);
    void dragResize(const QPointF& world, bool snapOn, bool keepAspect);
    void updateHover(const QPointF& pos, const QPointF& world);

    int entityAt(const QPointF& world) const;          // topmost id, or 0
    int handleAt(const QPointF& screen) const;         // corner 0..3 of a single selection, or -1
    bool onRotateHandle(const QPointF& screen) const;
    QPointF rotateHandlePos() const;                    // screen position
    QRectF bounds(const QList<int>& ids) const;         // world bounding box of those (and their children)
    QPointF corner(const Entity& e, int i) const;       // world position of corner i
    double snapValue(double v, bool snapOn) const;
    int resizable() const;                              // the one selected non-folder, or 0
    const QPixmap* pixmap(const QString& relativePath);
    void frameRect(QRectF worldRect);                   // animated pan + zoom to show it

    Scene* m_scene;
    QString m_root;
    QColor m_background = QColor("#1e1e24");
    QSize m_gameSize = QSize(960, 540);
    QHash<QString, QPixmap> m_pixmaps;

    QPointF m_camera = QPointF(-40, -40);
    double m_zoom = 1.0;
    bool m_antialiasing = true;
    QList<int> m_selection;
    int m_hovered = 0;

    Drag m_drag = Drag::None;
    bool m_dragStarted = false;       // aboutToEdit sent for this drag
    QPointF m_pressScreen;
    QPointF m_lastScreen;
    QPointF m_pressWorld;
    std::vector<Entity> m_dragStart;  // the moving entities as they were when the drag began
    int m_handle = -1;
    int m_anchor = 0;                 // move: the entity grabbed (it snaps to the grid)
    QPointF m_pivot;                  // rotate: centre of the selection
    double m_startAngle = 0;          // rotate: mouse angle when the drag began
    QList<int> m_boxBase;             // box select: selection to add to (Ctrl/Shift)
    QPointF m_mouseScreen;            // for the coordinates readout
    bool m_mouseInside = false;
    QVariantAnimation* m_frameAnim = nullptr;
    int m_selectedJoint = 0;
    int m_dragJoint = 0, m_dragJointEnd = 0;   // JointAnchor drag
};

} // namespace lumen
