// Globals: print, warn, require.

#include "core/api/ApiCommon.h"

#include "core/LogBus.h"

#include <QDir>
#include <QFile>

namespace lumen::api {
namespace {

int globalPrint(lua_State* L)
{
    log().info(joinArgs(L));
    return 0;
}

int globalWarn(lua_State* L)
{
    log().warning(joinArgs(L));
    return 0;
}

// require("scripts/utils") -> runs scripts/utils.luau once and returns its result.
int globalRequire(lua_State* L)
{
    LuauRuntime* rt = runtime(L);
    const QString path = rt->resolveModule(checkQString(L, 1));
    if (path.isEmpty())
        luaL_error(L, "module '%s' not found (paths are relative to the project folder)", lua_tostring(L, 1));

    lua_getfield(L, LUA_REGISTRYINDEX, ModulesKey);
    const int cache = lua_gettop(L);
    pushString(L, path);
    lua_rawget(L, cache);
    if (!lua_isnil(L, -1))
        return 1;   // already loaded
    lua_pop(L, 1);

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        luaL_error(L, "cannot read module '%s'", lua_tostring(L, 1));
    const QByteArray source = file.readAll();
    const QString chunkName = QDir(rt->projectRoot()).relativeFilePath(path);

    // Each module gets its own sandboxed globals, like a separate script.
    lua_State* M = lua_newthread(L);
    luaL_sandboxthread(M);
    if (!loadChunk(M, chunkName, source) || lua_pcall(M, 0, 1, 0) != 0) {
        lua_xmove(M, L, 1);
        lua_error(L);
    }
    lua_xmove(M, L, 1);   // module result
    lua_remove(L, -2);    // the thread

    pushString(L, path);
    lua_pushvalue(L, -2);
    lua_rawset(L, cache);
    return 1;
}

} // namespace

void registerGlobals(lua_State* L)
{
    lua_pushcfunction(L, globalPrint, "print");
    lua_setglobal(L, "print");
    lua_pushcfunction(L, globalWarn, "warn");
    lua_setglobal(L, "warn");
    lua_pushcfunction(L, globalRequire, "require");
    lua_setglobal(L, "require");

    lua_newtable(L);
    lua_setfield(L, LUA_REGISTRYINDEX, ModulesKey);
}

} // namespace lumen::api
