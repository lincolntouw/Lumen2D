#include "core/api/ApiCommon.h"

#include "core/GameSession.h"

#include <luacode.h>

#include <QStringList>

#include <cstdlib>

namespace lumen::api {

LuauRuntime* runtime(lua_State* L)
{
    return static_cast<LuauRuntime*>(lua_callbacks(L)->userdata);
}

GameWorld& world(lua_State* L)
{
    return runtime(L)->session()->world();
}

void pushString(lua_State* L, const QString& s)
{
    const QByteArray utf8 = s.toUtf8();
    lua_pushlstring(L, utf8.constData(), size_t(utf8.size()));
}

QString toQString(lua_State* L, int idx)
{
    size_t len = 0;
    const char* s = lua_tolstring(L, idx, &len);
    return s ? QString::fromUtf8(s, qsizetype(len)) : QString();
}

QString checkQString(lua_State* L, int idx)
{
    size_t len = 0;
    const char* s = luaL_checklstring(L, idx, &len);
    return QString::fromUtf8(s, qsizetype(len));
}

QString joinArgs(lua_State* L)
{
    QStringList parts;
    const int n = lua_gettop(L);
    for (int i = 1; i <= n; ++i) {
        size_t len = 0;
        const char* s = luaL_tolstring(L, i, &len);
        parts << QString::fromUtf8(s, qsizetype(len));
        lua_pop(L, 1);
    }
    return parts.join('\t');
}

double optField(lua_State* L, int idx, const char* key, double fallback)
{
    if (lua_isnoneornil(L, idx))
        return fallback;
    lua_getfield(L, idx, key);
    const double v = lua_isnil(L, -1) ? fallback : luaL_checknumber(L, -1);
    lua_pop(L, 1);
    return v;
}

bool loadChunk(lua_State* L, const QString& chunkName, QByteArray source)
{
    if (source.startsWith("\xEF\xBB\xBF"))   // UTF-8 BOM (Notepad adds one)
        source.remove(0, 3);

    lua_CompileOptions options = {};
    options.optimizationLevel = 1;
    options.debugLevel = 1;   // keep line numbers for error messages
    // Luau normally reads global paths like `game.window.title` once, when the
    // script loads ("imports"). game.window's fields change while the game
    // runs, so paths under `game` must be read every time.
    static const char* mutableGlobals[] = {"game", nullptr};
    options.mutableGlobals = mutableGlobals;

    size_t bytecodeSize = 0;
    char* bytecode = luau_compile(source.constData(), size_t(source.size()), &options, &bytecodeSize);
    const QByteArray chunk = ("=" + chunkName).toUtf8();   // '=' => use name as-is in errors
    const int status = luau_load(L, chunk.constData(), bytecode, bytecodeSize, 0);
    std::free(bytecode);
    return status == 0;
}

} // namespace lumen::api
