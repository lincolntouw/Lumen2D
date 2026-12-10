#pragma once
// LuauRuntime: owns one Luau VM for a GameSession, runs scripts as coroutines
// (the task scheduler) and guards against runaway scripts (the watchdog).
// The engine API itself (world, input, game, Color, ...) is in core/api/,
// one file per library, registered by the constructor.
//
// The full scripting API is documented in docs/SCRIPTING_API.md. When you add
// or change a binding in core/api/, update that file too.

#include "core/InputState.h"
#include "core/PhysicsWorld.h"

#include <QElapsedTimer>
#include <QSize>
#include <QString>
#include <functional>
#include <map>
#include <set>
#include <tuple>
#include <unordered_map>
#include <vector>

struct lua_State;

namespace lumen {

class GameSession;

// Who a signal belongs to (api/Signal.cpp). Engine signals are made the first
// time a script reads them (entity.touched, ...); Script ones by Signal.new().
enum class SignalOwner { Script, Game, Input, Entity, Window, Widget, Sound };
enum class SignalEvent {
    None,
    Updated,                                                        // game
    Touched, TouchEnded, Collided, SensorEntered, SensorExited,     // entity
    Closed, Resized,                                                // window
    Clicked, Changed, Submitted,                                    // widget
    KeyPressed, KeyReleased, MousePressed, MouseReleased, MouseMoved, WheelScrolled,   // input
    Ended,                                                          // sound
};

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

    // Once per frame: fires game.updated (game.onUpdate), then resumes tasks
    // that are due (task.wait / task.delay / task.defer).
    void update(double dt);

    // Start of a frame: fires input.keyPressed / mousePressed / ... for the
    // key and mouse events since the last frame (InputState::takeEvents).
    void dispatchInput(const std::vector<InputEvent>& events);

    // After the physics step: fires entity.touched / touchEnded for overlaps
    // that started or ended this frame.
    void dispatchTouches();

    // After the physics step: fires entity.collided for this frame's impacts
    // (PhysicsWorld::takeHits).
    void dispatchCollisions(const std::vector<PhysicsWorld::Hit>& hits);

    // After the physics step: fires sensor.sensorEntered / sensorExited for
    // this step's Box2D sensor events (PhysicsWorld::takeSensorEvents).
    void dispatchSensorEvents(const std::vector<PhysicsWorld::SensorEvent>& events);

    // Fires sound.ended for sounds that finished, and forgets released ones
    // (AudioMixer::takeEnded / takeReleased).
    void dispatchSoundEvents();

    // A game window was closed or resized (GameSession forwards these).
    enum class WindowEvent { Close, Resize };
    void windowEvent(int windowId, WindowEvent kind, QSize size = {});

    // --- signals (the Signal / Connection types, api/Signal.cpp) ---
    // Each signal has an id; its handlers are registry refs. fire() calls them
    // in order (each in its own coroutine, so they may task.wait), then
    // resumes the threads waiting in signal:wait().
    using PushArgs = std::function<int(lua_State*)>;
    int newSignal(SignalOwner owner = SignalOwner::Script, int ownerId = 0,
                  SignalEvent event = SignalEvent::None);
    // The engine signal for (owner, id, event), made if needed (`created` says so).
    int signalFor(SignalOwner owner, int ownerId, SignalEvent event, bool* created = nullptr);
    int findSignal(SignalOwner owner, int ownerId, SignalEvent event) const;   // 0 = none yet
    bool signalExists(int signal) const { return m_signals.count(signal) != 0; }
    SignalOwner signalOwner(int signal) const;
    bool hasListeners(int signal) const;   // connections or waiting threads
    int connect(int signal, int ref, bool once);   // -> connection id (takes the ref)
    void disconnect(int signal, int connection);
    bool isConnected(int signal, int connection) const;
    void disconnectAll(int signal);
    void addWaiter(int signal, lua_State* thread);   // the running thread, about to yield
    // dropOnError: a handler that errors is disconnected (game.updated: an
    // error every frame would flood the Output).
    void fire(int signal, const PushArgs& args = {}, bool dropOnError = false);
    void dropSignalsOf(SignalOwner owner, int ownerId);   // e.g. a destroyed widget

    // --- used by the C bindings in core/api/ ---
    GameSession* session() const { return m_session; }
    const QString& projectRoot() const { return m_projectRoot; }
    QString resolveModule(const QString& name) const;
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

    struct SignalConnection { int id; int ref; bool once; };
    struct SignalWaiter { int ref; lua_State* thread; };
    struct SignalData
    {
        SignalOwner owner = SignalOwner::Script;
        int ownerId = 0;
        SignalEvent event = SignalEvent::None;
        std::vector<SignalConnection> connections;
        std::vector<SignalWaiter> waiters;
    };
    std::unordered_map<int, SignalData> m_signals;
    std::map<std::tuple<int, int, int>, int> m_signalIndex;   // (owner, id, event) -> signal
    int m_nextSignal = 1, m_nextConnection = 1;
    int m_updated = 0;   // game.updated

    // Entities with touch / sensor / collision signals (dispatchTouches etc.).
    struct EntitySignals
    {
        int touched = 0, touchEnded = 0, collided = 0, sensorEntered = 0, sensorExited = 0;
        std::set<int> touching;   // ids overlapping last frame
    };
    std::map<int, EntitySignals> m_entitySignals;   // entity id -> its signals
    std::vector<Waiting> m_waiting;
    std::vector<lua_State*> m_cancelledThisPass;
    QElapsedTimer m_watchdog;
    int m_watchdogDepth = 0;
    int m_commandEnvRef = 0;   // thread whose globals the command bar uses (0 = not made yet)
};

} // namespace lumen
