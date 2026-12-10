#pragma once
// LuauRuntime: owns one Luau VM for a GameSession, runs scripts as coroutines
// (the task scheduler) and guards against runaway scripts (the watchdog).
// The engine API itself (world, input, game, Color, ...) is in core/api/,
// one file per library, registered by the constructor.
//
// The full scripting API is documented in docs/SCRIPTING_API.md. When you add
// or change a binding in core/api/, update that file too.

#include "core/PhysicsWorld.h"

#include <QElapsedTimer>
#include <QSize>
#include <QString>
#include <functional>
#include <map>
#include <set>
#include <vector>

struct lua_State;

namespace lumen {

class GameSession;

class LuauRuntime
{
public:
    // Max time a single script call (main chunk or one onUpdate) may run
    // before it is aborted - protects the editor from `while true do end`.
    static constexpr int ScriptTimeoutMs = 3000;

    LuauRuntime(GameSession* session, const QString& projectRoot);
    ~LuauRuntime();
    LuauRuntime(const LuauRuntime&) = delete;
    LuauRuntime& operator=(const LuauRuntime&) = delete;

    // Compiles and runs a script (path relative to the project folder).
    // Scripts run as coroutines, so they may call task.wait().
    // Errors are sent to the LogBus; returns false on failure.
    bool runFile(const QString& relativePath);

    // The command bar: runs one line of Luau in the running game. An
    // expression ("world.find('Player').x") gives its value back. Commands
    // share their own globals (x = 5, then x), not the scripts' locals.
    // Errors are logged too; `ok` = no error.
    struct CommandResult
    {
        bool ok = true;
        QString text;   // the values returned (tab-separated), or the error
        bool waiting = false;   // it called task.wait: the rest runs later
    };
    CommandResult runCommand(const QString& code);

    // Once per frame: calls every game.onUpdate(fn), then resumes tasks that
    // are due (task.wait / task.delay / task.defer).
    void update(double dt);

    // After the physics step: calls entity:onTouch / onTouchEnd handlers for
    // overlaps that started or ended this frame.
    void dispatchTouches();

    // After the physics step: calls entity:onCollide handlers for this
    // frame's impacts (PhysicsWorld::takeHits).
    void dispatchCollisions(const std::vector<PhysicsWorld::Hit>& hits);

    // After the physics step: calls sensor:onSensorEnter / onSensorExit for
    // this step's Box2D sensor events (PhysicsWorld::takeSensorEvents).
    void dispatchSensorEvents(const std::vector<PhysicsWorld::SensorEvent>& events);
    void addSensorCallback(int entityId, int ref, bool onExit);

    // A game window was closed or resized (GameSession forwards these).
    enum class WindowEvent { Close, Resize };
    void windowEvent(int windowId, WindowEvent kind, QSize size = {});

    // --- used by the C bindings in core/api/ ---
    GameSession* session() const { return m_session; }
    const QString& projectRoot() const { return m_projectRoot; }
    QString resolveModule(const QString& name) const;
    void addUpdateCallback(int ref) { m_updateRefs.push_back(ref); }
    void addTouchCallback(int entityId, int ref, bool onEnd);
    void addCollideCallback(int entityId, int ref);
    void addWindowCallback(int windowId, int ref, WindowEvent kind);
    // Calls the function behind registry ref `ref` in a new coroutine (so it
    // may call task.wait). pushArgs pushes the arguments and returns how many.
    bool callRef(int ref, const std::function<int(lua_State*)>& pushArgs = {});
    void armWatchdog();      // nestable: only the outermost call starts the clock
    void disarmWatchdog();
    bool watchdogExpired() const;

    // Task scheduler. The thread at stack index `idx` of `L` is resumed after
    // `delay` seconds of game time, with `nargs` values already on its stack;
    // if `passElapsed`, the seconds actually waited are passed instead.
    void schedule(lua_State* L, int idx, double delay, bool passElapsed, int nargs);
    void cancel(lua_State* thread);
    bool resumeThread(lua_State* thread, int nargs);   // logs errors + traceback
    double now() const;

private:
    struct Waiting
    {
        int ref;                  // registry ref keeping the thread alive
        lua_State* thread;
        double resumeAt;
        double scheduledAt;
        bool passElapsed;
        int nargs;
    };
    void runScheduler();

    GameSession* m_session;
    QString m_projectRoot;
    lua_State* m_L = nullptr;
    std::vector<int> m_updateRefs;   // registry refs to onUpdate functions
    struct TouchHandlers
    {
        std::vector<int> onTouch, onTouchEnd;   // registry refs
        std::vector<int> onCollide;
        std::vector<int> onSensorEnter, onSensorExit;
        std::set<int> touching;                 // ids overlapping last frame
    };
    std::map<int, TouchHandlers> m_touch;      // entity id -> handlers
    struct WindowHandlers { std::vector<int> onClose, onResize; };
    std::map<int, WindowHandlers> m_windowHandlers;
    std::vector<Waiting> m_waiting;
    std::vector<lua_State*> m_cancelledThisPass;
    QElapsedTimer m_watchdog;
    int m_watchdogDepth = 0;
    int m_commandEnvRef = 0;   // thread whose globals the command bar uses (0 = not made yet)
};

} // namespace lumen
