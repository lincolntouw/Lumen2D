// game library: the frame loop, time and screen size.

#include "core/api/ApiCommon.h"

#include "core/GameSession.h"

namespace lumen::api {
namespace {

int gameOnUpdate(lua_State* L)
{
    luaL_checktype(L, 1, LUA_TFUNCTION);
    runtime(L)->addUpdateCallback(lua_ref(L, 1));
    return 0;
}

int gameTime(lua_State* L)
{
    lua_pushnumber(L, runtime(L)->session()->elapsed());
    return 1;
}

int gameScreenSize(lua_State* L)
{
    const QSize s = runtime(L)->session()->viewportSize();
    lua_pushnumber(L, s.width());
    lua_pushnumber(L, s.height());
    return 2;
}

} // namespace

void registerGame(lua_State* L)
{
    static const luaL_Reg lib[] = {
        {"onUpdate", gameOnUpdate},
        {"time", gameTime},
        {"screenSize", gameScreenSize},
        {nullptr, nullptr},
    };
    luaL_register(L, "game", lib);
    lua_pop(L, 1);
}

} // namespace lumen::api