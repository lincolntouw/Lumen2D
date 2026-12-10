#pragma once
// GameView: a widget that draws a GameSession's world and feeds keyboard/mouse
// input back into it. The editor viewport and the exported player both use it.

#include <QHash>
#include <QPixmap>
#include <QWidget>

namespace lumen {

class GameSession;
struct Entity;

class GameView : public QWidget
{
    Q_OBJECT
public:
    explicit GameView(GameSession* session, QWidget* parent = nullptr);

    // Editor-only niceties: a background grid and mouse pan/zoom while the
    // game is NOT running. Off in the exported player.
    void setEditorMode(bool on) { m_editorMode = on; update(); }

    // Text drawn in the middle while the game isn't running ("Press F5...").
    void setIdleText(const QString& text) { m_idleText = text; update(); }

    // FPS / entity count overlay (demo builds: Ctrl+3).
    void setStatsVisible(bool on) { m_showStats = on; update(); }
    bool statsVisible() const { return m_showStats; }
    // Collision boxes, velocities and joints (demo Ctrl+3, Studio View menu).
    void setPhysicsVisible(bool on) { m_showPhysics = on; update(); }
    bool physicsVisible() const { return m_showPhysics; }

    // Small corner label, e.g. "DEMO BUILD".
    void setWatermark(const QString& text) { m_watermark = text; update(); }

    // Text selection in textSelectable entities (drag, double-click a word,
    // Ctrl+A while one is selected, Ctrl+C to copy).
    QString selectedText() const;
    int selectedEntity() const { return m_selEntity; }

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void keyReleaseEvent(QKeyEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void focusOutEvent(QFocusEvent*) override;

private:
    QPointF toWorld(QPointF screen) const;
    void drawGrid(QPainter& p);
    void drawStats(QPainter& p);
    void drawPhysics(QPainter& p);
    const QPixmap& pixmap(const QString& relativePath);
    // Topmost visible textSelectable entity with text under a screen point,
    // and the point in its frame. 0 if none.
    int selectableAt(QPointF screen, QPointF* local) const;
    QPointF toLocal(const Entity& e, QPointF screen) const;

    GameSession* m_session;
    QHash<QString, QPixmap> m_pixmaps;
    QString m_idleText;
    QString m_watermark;
    bool m_editorMode = false;
    bool m_showStats = false;
    bool m_showPhysics = false;
    bool m_panning = false;
    QPointF m_lastMouse;
    int m_selEntity = 0;          // entity whose text is selected (0 = none)
    int m_selAnchor = 0, m_selCursor = 0;
    bool m_selecting = false;     // dragging out a selection
};

} // namespace lumen
