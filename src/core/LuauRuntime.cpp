// LuauRuntime: the Luau VM, running scripts, and the task scheduler.
//
// The script API itself (world, input, camera, task, Color, ...) lives in
// src/core/api/, one file per library - see api/ApiCommon.h.
// Everything is documented for game developers in docs/SCRIPTING_API.md.

#include "core/LuauRuntime.h"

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
    api::registerEntity(m_L);
    api::registerColor(m_L);
    api::registerWorld(m_L);
    api::registerInput(m_L);
    api::registerGame(m_L);
    api::registerWindow(m_L);
    api::registerJoint(m_L);
    api::registerWidget(m_L);
    api::registerCamera(m_L);
    api::registerTask(m_L);
    api::registerEnum(m_L);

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

void LuauRuntime::addTouchCallback(int entityId, int ref, bool onEnd)
{
    TouchHandlers& h = m_touch[entityId];
    (onEnd ? h.onTouchEnd : h.onTouch).push_back(ref);
}

void LuauRuntime::addCollideCallback(int entityId, int ref)
{
    m_touch[entityId].onCollide.push_back(ref);
}

void LuauRuntime::dispatchCollisions(const std::vector<PhysicsWorld::Hit>& hits)
{
    if (m_touch.empty() || hits.empty())
        return;
    GameWorld& world = m_session->world();
    for (const PhysicsWorld::Hit& hit : hits) {
        for (int side = 0; side < 2; ++side) {
            const int self = side == 0 ? hit.a : hit.b;
            const int other = side == 0 ? hit.b : hit.a;
            auto it = m_touch.find(self);
            if (it == m_touch.end() || it->second.onCollide.empty())
                continue;
            // The normal points away from the other entity, towards this one.
            const QPointF normal = side == 0 ? -hit.normal : hit.normal;
            const std::vector<int> refs = it->second.onCollide;   // handlers may add more
            for (int ref : refs) {
                if (!world.find(self) || !world.find(other))
                    break;
                callRef(ref, [&](lua_State* L) {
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
}

void LuauRuntime::addSensorCallback(int entityId, int ref, bool onExit)
{
    TouchHandlers& h = m_touch[entityId];
    (onExit ? h.onSensorExit : h.onSensorEnter).push_back(ref);
}

void LuauRuntime::dispatchSensorEvents(const std::vector<PhysicsWorld::SensorEvent>& events)
{
    if (m_touch.empty() || events.empty())
        return;
    GameWorld& world = m_session->world();
    for (const PhysicsWorld::SensorEvent& ev : events) {
        auto it = m_touch.find(ev.sensor);
        if (it == m_touch.end())
            continue;
        const std::vector<int> refs = ev.enter ? it->second.onSensorEnter : it->second.onSensorExit;   // copy
        for (int ref : refs) {
            if (!world.find(ev.sensor) || !world.find(ev.visitor))
                break;   // destroyed by an earlier handler
            const int visitor = ev.visitor;
            callRef(ref, [visitor](lua_State* L) { api::pushEntity(L, visitor); return 1; });
        }
    }
}

void LuauRuntime::dispatchTouches()
{
    if (m_touch.empty())
        return;
    GameWorld& world = m_session->world();

    // Handlers may destroy entities or add handlers: work from a snapshot of ids.
    std::vector<int> ids;
    for (const auto& [id, h] : m_touch)
        ids.push_back(id);

    for (int id : ids) {
        auto it = m_touch.find(id);
        if (it == m_touch.end())
            continue;
        const Entity* e = world.find(id);
        if (!e) {   // destroyed: drop its handlers
            for (int ref : it->second.onTouch) lua_unref(m_L, ref);
            for (int ref : it->second.onTouchEnd) lua_unref(m_L, ref);
            for (int ref : it->second.onCollide) lua_unref(m_L, ref);
            for (int ref : it->second.onSensorEnter) lua_unref(m_L, ref);
            for (int ref : it->second.onSensorExit) lua_unref(m_L, ref);
            m_touch.erase(it);
            continue;
        }
        if (it->second.onTouch.empty() && it->second.onTouchEnd.empty())
            continue;   // only onCollide handlers
        // Half a pixel of slack, so a body resting on a floor counts as touching it.
        std::set<int> now;
        for (const Entity* other : physics::overlapping(world, *e, 0.5))
            now.insert(other->id);

        const std::set<int> before = it->second.touching;
        it->second.touching = now;
        const std::vector<int> onTouch = it->second.onTouch;       // copies: handlers may add more
        const std::vector<int> onTouchEnd = it->second.onTouchEnd;

        for (int other : now)
            if (!before.count(other))
                for (int ref : onTouch)
                    if (world.find(id) && world.find(other))
                        callRef(ref, [other](lua_State* L) { api::pushEntity(L, other); return 1; });
        // Not for destroyed entities: the handler couldn't read anything from them.
        for (int other : before)
            if (!now.count(other))
                for (int ref : onTouchEnd)
                    if (world.find(id) && world.find(other))
                        callRef(ref, [other](lua_State* L) { api::pushEntity(L, other); return 1; });
    }
}

void LuauRuntime::addWindowCallback(int windowId, int ref, WindowEvent kind)
{
    WindowHandlers& h = m_windowHandlers[windowId];
    (kind == WindowEvent::Close ? h.onClose : h.onResize).push_back(ref);
}

void LuauRuntime::windowEvent(int windowId, WindowEvent kind, QSize size)
{
    auto it = m_windowHandlers.find(windowId);
    if (it == m_windowHandlers.end())
        return;
    const std::vector<int> refs = kind == WindowEvent::Close ? it->second.onClose : it->second.onResize;
    for (int ref : refs)
        callRef(ref, [kind, size](lua_State* L) {
            if (kind == WindowEvent::Close)
                return 0;
            lua_pushnumber(L, size.width());
            lua_pushnumber(L, size.height());
            return 2;
        });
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
    // Each handler runs in a fresh coroutine so it may call task.wait().
    // Index loop: callbacks may register more callbacks while we iterate.
    for (size_t i = 0; i < m_updateRefs.size();) {
        const int ref = m_updateRefs[i];
        lua_State* co = lua_newthread(m_L);
        lua_getref(m_L, ref);
        lua_pushnumber(m_L, dt);
        lua_xmove(m_L, co, 2);

        const bool ok = resumeThread(co, 1);
        lua_pop(m_L, 1);   // the thread

        if (!ok) {
            log().error("(this game.onUpdate handler was disconnected)");
            lua_unref(m_L, ref);
            m_updateRefs.erase(m_updateRefs.begin() + qsizetype(i));
            continue;
        }
        ++i;
    }

    runScheduler();
}

} // namespace lumen