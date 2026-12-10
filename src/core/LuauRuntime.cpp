// LuauRuntime: the Luau VM, running scripts, and the task scheduler.
//
// The script API itself (world, input, camera, task, Color, ...) lives in
// src/core/api/, one file per library - see api/ApiCommon.h.
// Everything is documented for game developers in docs/SCRIPTING_API.md.

#include "core/LuauRuntime.h"

#include "core/Audio.h"
#include "core/GameSession.h"
#include "core/LogBus.h"
#include "core/Physics.h"
#include "core/api/ApiCommon.h"

#include <lua.h>
#include <lualib.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>

#include <algorithm>

namespace lumen {
namespace {

// Watchdog: aborts scripts that run too long (infinite loops).
void interruptCallback(lua_State* L, int gc)
{
    if (gc >= 0)
        return;   // called for GC steps, not a script interrupt
    LuauRuntime* rt = api::runtime(L);
    if (rt && rt->watchdogExpired()) {
        // Keeps firing until the outermost resume returns, so a script that
        // pcall()s the error can't keep looping.
        luaL_error(L, "script ran longer than %d ms and was stopped (infinite loop?)",
                   LuauRuntime::ScriptTimeoutMs);
    }
}

} // namespace

LuauRuntime::LuauRuntime(GameSession* session, const QString& projectRoot)
    : m_session(session)
    , m_projectRoot(projectRoot)
{
    m_L = luaL_newstate();
    lua_callbacks(m_L)->userdata = this;
    lua_callbacks(m_L)->interrupt = &interruptCallback;

    luaL_openlibs(m_L);
    api::registerGlobals(m_L);
    api::registerSignal(m_L);
    api::registerEntity(m_L);
    api::registerColor(m_L);
    api::registerWorld(m_L);
    api::registerInput(m_L);
    api::registerGame(m_L);
    api::registerWindow(m_L);
    api::registerJoint(m_L);
    api::registerRandom(m_L);
    api::registerWidget(m_L);
    api::registerCamera(m_L);
    api::registerTask(m_L);
    api::registerEnum(m_L);
    api::registerSound(m_L);
    api::registerFs(m_L);

    // Freeze the built-in libraries/globals. Each script then runs in its own
    // thread with a private global table (see runFile).
    luaL_sandbox(m_L);
}

LuauRuntime::~LuauRuntime()
{
    lua_close(m_L);
}

// ---- watchdog ----

void LuauRuntime::armWatchdog()
{
    if (m_watchdogDepth++ == 0)
        m_watchdog.start();
}

void LuauRuntime::disarmWatchdog()
{
    if (m_watchdogDepth > 0 && --m_watchdogDepth == 0)
        m_watchdog.invalidate();
}

bool LuauRuntime::watchdogExpired() const
{
    return m_watchdog.isValid() && m_watchdog.elapsed() > ScriptTimeoutMs;
}

QString LuauRuntime::resolveModule(const QString& name) const
{
    const QDir root(m_projectRoot);
    for (const QString& candidate : {name, name + ".luau", name + ".lua"}) {
        const QFileInfo fi(root.filePath(candidate));
        if (fi.isFile())
            return fi.canonicalFilePath();
    }
    return {};
}

// ---- task scheduler ----

double LuauRuntime::now() const
{
    return m_session->elapsed();
}

void LuauRuntime::schedule(lua_State* L, int idx, double delay, bool passElapsed, int nargs)
{
    Waiting w;
    w.thread = lua_tothread(L, idx);
    w.ref = lua_ref(L, idx);   // keeps the thread from being garbage collected
    w.scheduledAt = now();
    w.resumeAt = w.scheduledAt + std::max(0.0, delay);
    w.passElapsed = passElapsed;
    w.nargs = nargs;
    m_waiting.push_back(w);
}

void LuauRuntime::cancel(lua_State* thread)
{
    m_cancelledThisPass.push_back(thread);
    for (auto& [id, signal] : m_signals)   // waiting in signal:wait()
        for (auto w = signal.waiters.begin(); w != signal.waiters.end();)
            if (w->thread == thread) {
                lua_unref(m_L, w->ref);
                w = signal.waiters.erase(w);
            } else {
                ++w;
            }
    for (auto it = m_waiting.begin(); it != m_waiting.end();) {
        if (it->thread == thread) {
            lua_unref(m_L, it->ref);
            it = m_waiting.erase(it);
        } else {
            ++it;
        }
    }
}

bool LuauRuntime::resumeThread(lua_State* co, int nargs)
{
    armWatchdog();
    const int status = lua_resume(co, nullptr, nargs);
    disarmWatchdog();

    if (status == LUA_OK || status == LUA_YIELD)
        return true;

    QString message = lua_isstring(co, -1)
        ? api::toQString(co, -1)
        : QStringLiteral("(error object is a %1 value)").arg(luaL_typename(co, -1));
    const QString trace = QString::fromUtf8(lua_debugtrace(co)).trimmed();
    if (!trace.isEmpty())
        message += "\nStack traceback:\n" + trace;
    log().error(message);
    return false;
}

bool LuauRuntime::callRef(int ref, const std::function<int(lua_State*)>& pushArgs)
{
    lua_State* co = lua_newthread(m_L);
    lua_getref(m_L, ref);
    const int nargs = pushArgs ? pushArgs(m_L) : 0;
    lua_xmove(m_L, co, 1 + nargs);
    const bool ok = resumeThread(co, nargs);
    lua_pop(m_L, 1);   // the thread
    return ok;
}

// ---- signals ----

int LuauRuntime::newSignal(SignalOwner owner, int ownerId, SignalEvent event)
{
    const int id = m_nextSignal++;
    SignalData& d = m_signals[id];
    d.owner = owner;
    d.ownerId = ownerId;
    d.event = event;
    return id;
}

int LuauRuntime::findSignal(SignalOwner owner, int ownerId, SignalEvent event) const
{
    const auto it = m_signalIndex.find({int(owner), ownerId, int(event)});
    return it == m_signalIndex.end() ? 0 : it->second;
}

int LuauRuntime::signalFor(SignalOwner owner, int ownerId, SignalEvent event, bool* created)
{
    if (created)
        *created = false;
    if (const int id = findSignal(owner, ownerId, event))
        return id;
    const int id = newSignal(owner, ownerId, event);
    m_signalIndex[{int(owner), ownerId, int(event)}] = id;
    if (created)
        *created = true;
    if (owner == SignalOwner::Entity) {
        EntitySignals& es = m_entitySignals[ownerId];
        switch (event) {
        case SignalEvent::Touched:       es.touched = id; break;
        case SignalEvent::TouchEnded:    es.touchEnded = id; break;
        case SignalEvent::Collided:      es.collided = id; break;
        case SignalEvent::SensorEntered: es.sensorEntered = id; break;
        case SignalEvent::SensorExited:  es.sensorExited = id; break;
        default: break;
        }
    }
    return id;
}

SignalOwner LuauRuntime::signalOwner(int signal) const
{
    const auto it = m_signals.find(signal);
    return it == m_signals.end() ? SignalOwner::Script : it->second.owner;
}

bool LuauRuntime::hasListeners(int signal) const
{
    if (!signal)
        return false;
    const auto it = m_signals.find(signal);
    return it != m_signals.end() && (!it->second.connections.empty() || !it->second.waiters.empty());
}

int LuauRuntime::connect(int signal, int ref, bool once)
{
    const auto it = m_signals.find(signal);
    if (it == m_signals.end()) {
        lua_unref(m_L, ref);
        return 0;
    }
    const int id = m_nextConnection++;
    it->second.connections.push_back({id, ref, once});
    return id;
}

void LuauRuntime::disconnect(int signal, int connection)
{
    const auto it = m_signals.find(signal);
    if (it == m_signals.end())
        return;
    auto& list = it->second.connections;
    for (auto c = list.begin(); c != list.end(); ++c)
        if (c->id == connection) {
            lua_unref(m_L, c->ref);
            list.erase(c);
            return;
        }
}

bool LuauRuntime::isConnected(int signal, int connection) const
{
    const auto it = m_signals.find(signal);
    if (it == m_signals.end())
        return false;
    for (const SignalConnection& c : it->second.connections)
        if (c.id == connection)
            return true;
    return false;
}

void LuauRuntime::disconnectAll(int signal)
{
    const auto it = m_signals.find(signal);
    if (it == m_signals.end())
        return;
    for (const SignalConnection& c : it->second.connections)
        lua_unref(m_L, c.ref);
    it->second.connections.clear();
}

void LuauRuntime::addWaiter(int signal, lua_State* thread)
{
    const auto it = m_signals.find(signal);
    if (it == m_signals.end())
        return;
    lua_pushthread(thread);
    const int ref = lua_ref(thread, -1);   // keeps the waiting thread alive
    lua_pop(thread, 1);
    it->second.waiters.push_back({ref, thread});
}

void LuauRuntime::fire(int signal, const PushArgs& args, bool dropOnError)
{
    auto it = m_signals.find(signal);
    if (it == m_signals.end() || (it->second.connections.empty() && it->second.waiters.empty()))
        return;
    // Snapshots: handlers may connect, disconnect or fire again while we go.
    const std::vector<SignalConnection> connections = it->second.connections;
    const std::vector<SignalWaiter> waiters = std::exchange(it->second.waiters, {});

    for (const SignalConnection& c : connections) {
        if (!isConnected(signal, c.id))
            continue;   // disconnected by an earlier handler
        int ref = c.ref;
        bool unrefAfter = false;
        if (c.once) {   // off the list before it runs, so it can't run twice
            auto& list = m_signals[signal].connections;
            list.erase(std::find_if(list.begin(), list.end(),
                                    [&](const SignalConnection& x) { return x.id == c.id; }));
            unrefAfter = true;
        }
        const bool ok = callRef(ref, args);
        if (unrefAfter)
            lua_unref(m_L, ref);
        if (!ok && dropOnError && isConnected(signal, c.id)) {
            log().error("(this handler was disconnected)");
            disconnect(signal, c.id);
        }
    }
    for (const SignalWaiter& w : waiters) {
        if (lua_costatus(m_L, w.thread) == LUA_COSUS) {
            const int nargs = args ? args(w.thread) : 0;
            resumeThread(w.thread, nargs);
        }
        lua_unref(m_L, w.ref);
    }
}

void LuauRuntime::dropSignalsOf(SignalOwner owner, int ownerId)
{
    for (auto it = m_signals.begin(); it != m_signals.end();) {
        if (it->second.owner == owner && it->second.ownerId == ownerId && owner != SignalOwner::Script) {
            for (const SignalConnection& c : it->second.connections)
                lua_unref(m_L, c.ref);
            for (const SignalWaiter& w : it->second.waiters)
                lua_unref(m_L, w.ref);   // never resumed: what they waited for is gone
            m_signalIndex.erase({int(owner), ownerId, int(it->second.event)});
            it = m_signals.erase(it);
        } else {
            ++it;
        }
    }
    if (owner == SignalOwner::Entity)
        m_entitySignals.erase(ownerId);
}

// ---- engine events -> signals ----

void LuauRuntime::dispatchCollisions(const std::vector<PhysicsWorld::Hit>& hits)
{
    if (m_entitySignals.empty() || hits.empty())
        return;
    GameWorld& world = m_session->world();
    for (const PhysicsWorld::Hit& hit : hits) {
        for (int side = 0; side < 2; ++side) {
            const int self = side == 0 ? hit.a : hit.b;
            const int other = side == 0 ? hit.b : hit.a;
            auto it = m_entitySignals.find(self);
            if (it == m_entitySignals.end() || !hasListeners(it->second.collided))
                continue;
            if (!world.find(self) || !world.find(other))
                continue;
            // The normal points away from the other entity, towards this one.
            const QPointF normal = side == 0 ? -hit.normal : hit.normal;
            fire(it->second.collided, [&](lua_State* L) {
                api::pushEntity(L, other);
                lua_createtable(L, 0, 5);
                lua_pushnumber(L, hit.speed);       lua_setfield(L, -2, "speed");
                lua_pushnumber(L, normal.x());      lua_setfield(L, -2, "normalX");
                lua_pushnumber(L, normal.y());      lua_setfield(L, -2, "normalY");
                lua_pushnumber(L, hit.point.x());   lua_setfield(L, -2, "x");
                lua_pushnumber(L, hit.point.y());   lua_setfield(L, -2, "y");
                return 2;
            });
        }
    }
}

void LuauRuntime::dispatchSensorEvents(const std::vector<PhysicsWorld::SensorEvent>& events)
{
    if (m_entitySignals.empty() || events.empty())
        return;
    GameWorld& world = m_session->world();
    for (const PhysicsWorld::SensorEvent& ev : events) {
        auto it = m_entitySignals.find(ev.sensor);
        if (it == m_entitySignals.end())
            continue;
        const int signal = ev.enter ? it->second.sensorEntered : it->second.sensorExited;
        if (!hasListeners(signal) || !world.find(ev.sensor) || !world.find(ev.visitor))
            continue;   // (destroyed by an earlier handler)
        const int visitor = ev.visitor;
        fire(signal, [visitor](lua_State* L) { api::pushEntity(L, visitor); return 1; });
    }
}

void LuauRuntime::dispatchTouches()
{
    if (m_entitySignals.empty())
        return;
    GameWorld& world = m_session->world();

    // Handlers may destroy entities or connect more: work from a snapshot of ids.
    std::vector<int> ids;
    ids.reserve(m_entitySignals.size());
    for (const auto& [id, s] : m_entitySignals)
        ids.push_back(id);

    for (int id : ids) {
        auto it = m_entitySignals.find(id);
        if (it == m_entitySignals.end())
            continue;
        const Entity* e = world.find(id);
        if (!e) {   // destroyed: drop its signals and their handlers
            dropSignalsOf(SignalOwner::Entity, id);
            continue;
        }
        const int touched = it->second.touched, touchEnded = it->second.touchEnded;
        if (!hasListeners(touched) && !hasListeners(touchEnded)) {
            it->second.touching.clear();   // nobody listens: start afresh when someone does
            continue;
        }
        // Half a pixel of slack, so a body resting on a floor counts as touching it.
        std::set<int> now;
        for (const Entity* other : physics::overlapping(world, *e, 0.5))
            now.insert(other->id);

        const std::set<int> before = std::exchange(it->second.touching, now);
        for (int other : now)
            if (!before.count(other) && world.find(id) && world.find(other))
                fire(touched, [other](lua_State* L) { api::pushEntity(L, other); return 1; });
        // Not for destroyed entities: the handler couldn't read anything from them.
        for (int other : before)
            if (!now.count(other) && world.find(id) && world.find(other))
                fire(touchEnded, [other](lua_State* L) { api::pushEntity(L, other); return 1; });
    }
}

void LuauRuntime::windowEvent(int windowId, WindowEvent kind, QSize size)
{
    const int signal = findSignal(SignalOwner::Window, windowId,
                                  kind == WindowEvent::Close ? SignalEvent::Closed : SignalEvent::Resized);
    fire(signal, [kind, size](lua_State* L) {
        if (kind == WindowEvent::Close)
            return 0;
        lua_pushnumber(L, size.width());
        lua_pushnumber(L, size.height());
        return 2;
    });
}

void LuauRuntime::dispatchInput(const std::vector<InputEvent>& events)
{
    for (const InputEvent& ev : events) {
        SignalEvent kind = SignalEvent::None;
        switch (ev.kind) {
        case InputEvent::KeyDown:   kind = SignalEvent::KeyPressed; break;
        case InputEvent::KeyUp:     kind = SignalEvent::KeyReleased; break;
        case InputEvent::MouseDown: kind = SignalEvent::MousePressed; break;
        case InputEvent::MouseUp:   kind = SignalEvent::MouseReleased; break;
        case InputEvent::MouseMove: kind = SignalEvent::MouseMoved; break;
        case InputEvent::Wheel:     kind = SignalEvent::WheelScrolled; break;
        }
        const int signal = findSignal(SignalOwner::Input, 0, kind);
        if (!hasListeners(signal))
            continue;
        fire(signal, [&ev](lua_State* L) {
            switch (ev.kind) {
            case InputEvent::KeyDown:
            case InputEvent::KeyUp:
                api::pushString(L, api::keyName(ev.key));
                return 1;
            case InputEvent::MouseDown:
            case InputEvent::MouseUp:
                api::pushString(L, api::mouseButtonName(ev.button));
                lua_pushnumber(L, ev.world.x());
                lua_pushnumber(L, ev.world.y());
                return 3;
            case InputEvent::MouseMove:
                lua_pushnumber(L, ev.world.x());
                lua_pushnumber(L, ev.world.y());
                return 2;
            case InputEvent::Wheel:
                lua_pushnumber(L, ev.delta);
                return 1;
            }
            return 0;
        });
    }
}

void LuauRuntime::dispatchSoundEvents()
{
    AudioMixer* mixer = m_session->audio();
    if (!mixer)
        return;
    for (int voice : mixer->takeEnded())
        fire(findSignal(SignalOwner::Sound, voice, SignalEvent::Ended));
    for (int voice : mixer->takeReleased())
        dropSignalsOf(SignalOwner::Sound, voice);
}

void LuauRuntime::runScheduler()
{
    if (m_waiting.empty())
        return;

    // Take everything that is due. Threads that wait again while running are
    // added to m_waiting and run on a later frame, so task.wait() in a loop
    // can never spin forever inside one frame.
    const double t = now();
    std::vector<Waiting> due;
    for (auto it = m_waiting.begin(); it != m_waiting.end();) {
        if (it->resumeAt <= t) {
            due.push_back(*it);
            it = m_waiting.erase(it);
        } else {
            ++it;
        }
    }
    std::stable_sort(due.begin(), due.end(),
                     [](const Waiting& a, const Waiting& b) { return a.resumeAt < b.resumeAt; });

    m_cancelledThisPass.clear();
    for (const Waiting& w : due) {
        const bool cancelled = std::find(m_cancelledThisPass.begin(), m_cancelledThisPass.end(),
                                         w.thread) != m_cancelledThisPass.end();
        if (!cancelled && lua_costatus(m_L, w.thread) == LUA_COSUS) {
            int nargs = w.nargs;
            if (w.passElapsed) {
                lua_pushnumber(w.thread, t - w.scheduledAt);
                nargs = 1;
            }
            resumeThread(w.thread, nargs);
        }
        lua_unref(m_L, w.ref);
    }
    m_cancelledThisPass.clear();
}

// ---- running scripts ----

bool LuauRuntime::runFile(const QString& relativePath)
{
    QFile file(QDir(m_projectRoot).filePath(relativePath));
    if (!file.open(QIODevice::ReadOnly)) {
        log().error(QStringLiteral("Cannot open script '%1'").arg(relativePath));
        return false;
    }

    // Each script runs as its own coroutine with private globals, so it can
    // call task.wait() at the top level.
    lua_State* T = lua_newthread(m_L);
    luaL_sandboxthread(T);

    bool ok = api::loadChunk(T, relativePath, file.readAll());
    if (ok)
        ok = resumeThread(T, 0);
    else
        log().error(api::toQString(T, -1));

    lua_pop(m_L, 1);   // the thread (kept alive by the scheduler if it waits)
    return ok;
}

LuauRuntime::CommandResult LuauRuntime::runCommand(const QString& code)
{
    CommandResult result;
    if (code.trimmed().isEmpty())
        return result;

    // One sandboxed thread holds the command bar's globals; each command runs
    // in a child thread of it (children share their parent's globals).
    if (!m_commandEnvRef) {
        lua_State* env = lua_newthread(m_L);
        luaL_sandboxthread(env);
        m_commandEnvRef = lua_ref(m_L, -1);
        lua_pop(m_L, 1);
    }
    lua_getref(m_L, m_commandEnvRef);
    lua_State* env = lua_tothread(m_L, -1);
    lua_State* co = lua_newthread(env);

    // As an expression first, so `player.x` shows its value; else a statement.
    bool loaded = api::loadChunk(co, "command", ("return " + code).toUtf8());
    if (!loaded) {
        lua_settop(co, 0);
        loaded = api::loadChunk(co, "command", code.toUtf8());
    }
    if (!loaded) {
        result.ok = false;
        result.text = api::toQString(co, -1);
        log().error(result.text);
    } else {
        armWatchdog();
        const int status = lua_resume(co, nullptr, 0);
        disarmWatchdog();
        if (status == LUA_OK) {
            QStringList values;
            for (int i = 1; i <= lua_gettop(co); ++i) {
                size_t len = 0;
                const char* s = luaL_tolstring(co, i, &len);
                values << QString::fromUtf8(s, qsizetype(len));
                lua_pop(co, 1);
            }
            result.text = values.join('\t');
            if (!result.text.isEmpty())
                log().info(result.text);
        } else if (status == LUA_YIELD) {
            result.waiting = true;   // task.wait(): the scheduler resumes it
        } else {
            result.ok = false;
            result.text = lua_isstring(co, -1) ? api::toQString(co, -1) : QStringLiteral("error");
            log().error(result.text);
        }
    }
    lua_pop(env, 1);   // the command's thread (the scheduler keeps its own ref if it waits)
    lua_pop(m_L, 1);   // env
    return result;
}

void LuauRuntime::update(double dt)
{
    if (!m_updated)
        m_updated = signalFor(SignalOwner::Game, 0, SignalEvent::Updated);
    fire(m_updated, [dt](lua_State* L) { lua_pushnumber(L, dt); return 1; }, true);
    runScheduler();
}

} // namespace lumen