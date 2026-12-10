#pragma once
// GameSession: one "play" of a project. Owns the world, the input state and
// the Luau runtime, and drives the frame loop (~60 fps).
//
// Used by the editor viewport (Run > Play) and by the exported player, so a
// game behaves the same in both.

#include "core/GameWorld.h"
#include "core/InputState.h"
#include "core/Project.h"

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QWidget>
#include <map>
#include <QSize>
#include <QTimer>
#include <memory>

namespace lumen {

class AudioMixer;
class LuauRuntime;
class PhysicsWorld;

// A window the game can see from scripts (the `Window` type). Id 1 is the
// game's own window (`game.window`); Window.new() makes more.
struct GameWindowState
{
    QPointer<QWidget> widget;   // null for the main window inside the editor
    bool owned = false;         // made by Window.new: deleted when the game stops
    bool open = true;
    // The main window inside the editor isn't a real window (the game runs in
    // the Viewport tab), so its settings are only remembered here.
    QString title;
    QSize size;
    QPoint position;
    bool resizable = true, visible = true, alwaysOnTop = false, fullscreen = false;
    double opacity = 1;
    QColor background;
};

// A Qt widget a script made with window:add (api/Widget.cpp).
struct GameWidget
{
    QPointer<QWidget> widget;   // null once its window closed (and deleted it)
    int windowId = 0;
    int kind = 0;               // Enum.Widget value
};

class GameSession : public QObject
{
    Q_OBJECT
public:
    explicit GameSession(QObject* parent = nullptr);
    ~GameSession() override;

    // Clears the world, runs the project's main script and starts ticking.
    // Returns false if the main script failed (the error is logged).
    bool start(const Project& project);
    void stop();
    void restart();

    bool isRunning() const { return m_running; }
    bool isPaused() const { return m_paused; }

    // Entity outlined by GameView (the Live Explorer's selection); 0 = none.
    int highlightedEntity = 0;
    void setPaused(bool paused);

    // Runs one frame of dt seconds: scripts, physics, touches, camera. The
    // frame timer calls it with the real time since the last frame.
    void advance(double dt);
    // Tests: start() doesn't start the frame timer; call advance() yourself
    // (e.g. 1/60 at a time) so runs are repeatable.
    void setManualStepping(bool on) { m_manualStepping = on; }

    // The command bar: one line of Luau in the running game (see
    // LuauRuntime::runCommand). Fails with a message when nothing is running.
    struct CommandResult { bool ok = true; QString text; bool waiting = false; };
    CommandResult runCommand(const QString& code);

    GameWorld& world() { return m_world; }
    PhysicsWorld& physics() { return *m_physics; }   // Box2D: bodies, forces, joints
    InputState& input() { return m_input; }
    AudioMixer* audio() const { return m_audio.get(); }   // null when not running
    std::shared_ptr<AudioMixer> audioShared() const { return m_audio; }
    const Project& project() const { return m_project; }

    double elapsed() const { return m_elapsed; }   // seconds of game time
    double fps() const { return m_fps; }   // measured
    // The frame rate the game aims for (game.setFrameRate); 0 = the monitor's.
    void setFrameRate(int fps);
    int frameRate() const { return m_frameRate; }
    double targetFrameRate() const;        // frameRate, or the monitor's refresh rate for 0
    static constexpr double PhysicsStep = 1.0 / 60;   // seconds: physics always steps at 60 Hz

    QSize viewportSize() const { return m_viewportSize; }
    void setViewportSize(QSize size) { m_viewportSize = size; }

    // The real window the game runs in (the player's), or null (the editor).
    void setHostWindow(QWidget* window) { m_hostWindow = window; }
    bool hasHostWindow() const { return m_hostWindow != nullptr; }
    static constexpr int MainWindowId = 1;
    GameWindowState* window(int id);     // null if unknown
    int createWindow();                  // Window.new(): an empty top-level window
    void requestQuit();                  // game.window:close()

    // Widgets made by scripts (window:add). Deleted when the game stops.
    // game.window's widgets sit on top of the GameView the game is drawn in.
    void setView(QWidget* view) { m_view = view; }
    QWidget* widgetParent(int windowId);  // null if the window is gone (or has no view)
    int addWidget(QWidget* widget, int windowId, int kind);
    GameWidget* widget(int id);           // null if unknown
    void removeWidget(int id);            // deletes it

signals:
    void started();
    void stopped();
    void ticked(double dt);          // after every frame update; repaint here
    void quitRequested();            // the player closes its window, the editor stops

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;   // window close/resize

private:
    void onFrame();
    void scheduleFrame();   // the frame timer, for the next frame's deadline
    void closeOwnedWindows();
    void updateCamera(double dt);   // camera.follow / bounds / shake

    Project m_project;
    GameWorld m_world;
    InputState m_input;
    std::unique_ptr<PhysicsWorld> m_physics;
    std::unique_ptr<LuauRuntime> m_runtime;
    std::shared_ptr<AudioMixer> m_audio;

    QTimer m_timer;
    QElapsedTimer m_clock;
    qint64 m_lastFrameNs = 0;
    qint64 m_nextFrameNs = 0;     // when the next frame is due
    int m_frameRate = 60;
    double m_physicsTime = 0;     // game time not yet simulated (less than one PhysicsStep)
    double m_elapsed = 0;
    double m_fps = 0;
    bool m_running = false;
    bool m_paused = false;
    bool m_manualStepping = false;
    QSize m_viewportSize{960, 540};
    QWidget* m_hostWindow = nullptr;
    std::map<int, GameWindowState> m_windows;
    int m_nextWindowId = 2;
    QPointer<QWidget> m_view;
    std::map<int, GameWidget> m_widgets;
    int m_nextWidgetId = 1;
    void deleteWidgets();
    void removeWidgetsOf(int windowId);
};

} // namespace lumen
