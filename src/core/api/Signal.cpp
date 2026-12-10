// Signal and Connection types: events scripts connect to, like Roblox's
// RBXScriptSignal / RBXScriptConnection.
//
//   local c = entity.touched:connect(function(other) ... end)   -- -> Connection
//   c:disconnect()            c.connected                         -- false now
//   entity.touched:once(fn)   -- runs once, then disconnects itself
//   local other = entity.touched:wait()   -- pauses this script until it fires
//   local s = Signal.new()    s:connect(fn)   s:fire(1, 2)          -- your own
//
// A Signal value is just an id: the handlers are kept by LuauRuntime (fire,
// connect, ...). Engine signals (entity.touched, game.updated, ...) are made
// the first time a script reads them, and only scripts' own signals can be
// fired from Luau.

#include "core/api/ApiCommon.h"

#include <cstring>

namespace lumen::api {
namespace {

constexpr const char* SignalMeta = "Lumen.Signal";
constexpr const char* ConnectionMeta = "Lumen.Connection";

struct ConnectionData { int signal; int connection; };

int checkSignal(lua_State* L, int idx)
{
    const int id = *static_cast<int*>(luaL_checkudata(L, idx, SignalMeta));
    return id;
}

// A Signal whose owner is still there (a destroyed entity's signals are gone).
int checkLiveSignal(lua_State* L, int idx)
{
    const int id = checkSignal(L, idx);
    if (!runtime(L)->signalExists(id))
        luaL_error(L, "this signal's entity, window, widget or sound is gone");
    return id;
}

void pushConnection(lua_State* L, int signal, int connection)
{
    auto* data = static_cast<ConnectionData*>(lua_newuserdata(L, sizeof(ConnectionData)));
    data->signal = signal;
    data->connection = connection;
    luaL_getmetatable(L, ConnectionMeta);
    lua_setmetatable(L, -2);
}

int connectImpl(lua_State* L, bool once)
{
    const int signal = checkLiveSignal(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    return connectSignal(L, signal, 2, once);
}

int signalConnect(lua_State* L) { return connectImpl(L, false); }
int signalOnce(lua_State* L) { return connectImpl(L, true); }

// signal:wait() -> the values it fires with. Pauses this script until then.
int signalWait(lua_State* L)
{
    const int signal = checkLiveSignal(L, 1);
    if (!lua_isyieldable(L))
        luaL_error(L, "signal:wait() can't be used here (not inside a script, task or handler)");
    runtime(L)->addWaiter(signal, L);
    return lua_yield(L, 0);
}

int signalFire(lua_State* L)
{
    const int signal = checkLiveSignal(L, 1);
    if (runtime(L)->signalOwner(signal) != SignalOwner::Script)
        luaL_error(L, "only signals made with Signal.new() can be fired from a script");
    const int first = 2, count = lua_gettop(L) - 1;
    runtime(L)->fire(signal, [L, first, count](lua_State* to) {
        luaL_checkstack(to, count + 1, "signal:fire: too many values");
        for (int i = 0; i < count; ++i)
            lua_xpush(L, to, first + i);
        return count;
    });
    return 0;
}

int signalDisconnectAll(lua_State* L)
{
    const int signal = checkLiveSignal(L, 1);
    if (runtime(L)->signalOwner(signal) != SignalOwner::Script)
        luaL_error(L, "disconnectAll is only for signals made with Signal.new() "
                      "(disconnect your own connections from engine signals)");
    runtime(L)->disconnectAll(signal);
    return 0;
}

int signalIndex(lua_State* L)
{
    checkSignal(L, 1);
    const char* key = luaL_checkstring(L, 2);
    static const luaL_Reg methods[] = {
        {"connect", signalConnect}, {"once", signalOnce}, {"wait", signalWait},
        {"fire", signalFire}, {"disconnectAll", signalDisconnectAll}, {nullptr, nullptr},
    };
    for (const luaL_Reg* m = methods; m->name; ++m)
        if (std::strcmp(key, m->name) == 0) {
            lua_pushcfunction(L, m->func, m->name);
            return 1;
        }
    // Roblox habits: say what it's called here.
    if (std::strcmp(key, "Connect") == 0 || std::strcmp(key, "Once") == 0 || std::strcmp(key, "Wait") == 0
        || std::strcmp(key, "Fire") == 0)
        luaL_error(L, "Signal has no '%s': Lumen2D names are camelCase (connect, once, wait, fire)", key);
    luaL_error(L, "Signal has no '%s' (it has connect, once, wait, fire and disconnectAll)", key);
    return 0;
}

int signalToString(lua_State* L)
{
    lua_pushstring(L, "Signal");
    return 1;
}

int signalEq(lua_State* L)
{
    lua_pushboolean(L, checkSignal(L, 1) == checkSignal(L, 2));
    return 1;
}

// Signal.new() -> a signal of your own: s:fire(...) calls everything connected.
int signalNew(lua_State* L)
{
    pushSignal(L, runtime(L)->newSignal());
    return 1;
}

// ---- Connection ----

ConnectionData& checkConnection(lua_State* L, int idx)
{
    return *static_cast<ConnectionData*>(luaL_checkudata(L, idx, ConnectionMeta));
}

int connectionDisconnect(lua_State* L)
{
    const ConnectionData& c = checkConnection(L, 1);
    runtime(L)->disconnect(c.signal, c.connection);
    return 0;
}

int connectionIndex(lua_State* L)
{
    const ConnectionData& c = checkConnection(L, 1);
    const char* key = luaL_checkstring(L, 2);
    if (std::strcmp(key, "disconnect") == 0) {
        lua_pushcfunction(L, connectionDisconnect, "disconnect");
        return 1;
    }
    if (std::strcmp(key, "connected") == 0) {
        lua_pushboolean(L, runtime(L)->isConnected(c.signal, c.connection));
        return 1;
    }
    if (std::strcmp(key, "Disconnect") == 0 || std::strcmp(key, "Connected") == 0)
        luaL_error(L, "Connection has no '%s': Lumen2D names are camelCase (disconnect, connected)", key);
    luaL_error(L, "Connection has no '%s' (it has disconnect and connected)", key);
    return 0;
}

int connectionToString(lua_State* L)
{
    const ConnectionData& c = checkConnection(L, 1);
    lua_pushstring(L, runtime(L)->isConnected(c.signal, c.connection) ? "Connection(connected)"
                                                                        : "Connection(disconnected)");
    return 1;
}

void newMeta(lua_State* L, const char* name, const char* type, lua_CFunction index, lua_CFunction toString,
             lua_CFunction eq)
{
    luaL_newmetatable(L, name);
    lua_pushcfunction(L, index, "__index");
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, toString, "__tostring");
    lua_setfield(L, -2, "__tostring");
    if (eq) {
        lua_pushcfunction(L, eq, "__eq");
        lua_setfield(L, -2, "__eq");
    }
    lua_pushstring(L, type);
    lua_setfield(L, -2, "__type");
    lua_pop(L, 1);
}

} // namespace

void pushSignal(lua_State* L, int signal)
{
    *static_cast<int*>(lua_newuserdata(L, sizeof(int))) = signal;
    luaL_getmetatable(L, SignalMeta);
    lua_setmetatable(L, -2);
}

int connectSignal(lua_State* L, int signal, int fnIdx, bool once)
{
    luaL_checktype(L, fnIdx, LUA_TFUNCTION);
    const int connection = runtime(L)->connect(signal, lua_ref(L, fnIdx), once);
    pushConnection(L, signal, connection);
    return 1;
}

void registerSignal(lua_State* L)
{
    newMeta(L, SignalMeta, "Signal", signalIndex, signalToString, signalEq);
    newMeta(L, ConnectionMeta, "Connection", connectionIndex, connectionToString, nullptr);

    static const luaL_Reg lib[] = {
        {"new", signalNew},
        {nullptr, nullptr},
    };
    luaL_register(L, "Signal", lib);
    lua_pop(L, 1);
}

} // namespace lumen::api
