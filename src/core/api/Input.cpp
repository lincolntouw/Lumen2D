// input library: keyboard and mouse polling.

#include "core/api/ApiCommon.h"

#include "core/GameSession.h"

#include <QHash>
#include <QKeySequence>

namespace lumen::api {
namespace {

// "Left", "Space", "A", "F1" ... -> Qt::Key (0 if unknown)
int keyFromName(const QString& name)
{
    static QHash<QString, int> cache;
    auto it = cache.constFind(name);
    if (it != cache.constEnd())
        return *it;

    int key = 0;
    const QKeySequence seq = QKeySequence::fromString(name, QKeySequence::PortableText);
    if (seq.count() == 1)
        key = seq[0].key();
    cache.insert(name, key);
    return key;
}

int inputIsKeyDown(lua_State* L)
{
    const int key = keyFromName(checkQString(L, 1));
    if (key == 0)
        luaL_error(L, "unknown key name '%s' (try \"A\", \"Space\", \"Left\", \"F1\")", lua_tostring(L, 1));
    lua_pushboolean(L, runtime(L)->session()->input().keysDown.contains(key));
    return 1;
}

int inputIsMouseDown(lua_State* L)
{
    lua_pushboolean(L, runtime(L)->session()->input().mouseDown);
    return 1;
}

int inputMousePosition(lua_State* L)
{
    const QPointF p = runtime(L)->session()->input().mouseWorld;
    lua_pushnumber(L, p.x());
    lua_pushnumber(L, p.y());
    return 2;
}

int inputMouseScreenPosition(lua_State* L)
{
    const QPointF p = runtime(L)->session()->input().mouseScreen;
    lua_pushnumber(L, p.x());
    lua_pushnumber(L, p.y());
    return 2;
}

} // namespace

void registerInput(lua_State* L)
{
    static const luaL_Reg lib[] = {
        {"isKeyDown", inputIsKeyDown},
        {"isMouseDown", inputIsMouseDown},
        {"mousePosition", inputMousePosition},
        {"mouseScreenPosition", inputMouseScreenPosition},
        {nullptr, nullptr},
    };
    luaL_register(L, "input", lib);
    lua_pop(L, 1);
}

} // namespace lumen::api