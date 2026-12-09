#pragma once
// ViewportPanel: the "Viewport" tab - a live preview of the 2D game world.
// Run > Play starts a GameSession here, exactly like the exported game would.
//
// Future work: show a scene (placed entities) while NOT playing, selection,
// gizmos for moving things around... See docs/ROADMAP.md.

#include <QWidget>

namespace lumen {

class GameSession;
class GameView;
struct Project;

class ViewportPanel : public QWidget
{
    Q_OBJECT
public:
    explicit ViewportPanel(QWidget* parent = nullptr);

    void play(const Project& project);
    void stop();
    bool isPlaying() const;
    void setProjectBackground(const QColor& color);

    GameSession* session() const { return m_session; }
    GameView* view() const { return m_view; }

signals:
    void playStateChanged(bool playing);

private:
    GameSession* m_session;
    GameView* m_view;
};

} // namespace lumen
