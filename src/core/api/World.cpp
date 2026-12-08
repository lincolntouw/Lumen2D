// world library: entities, scenes, camera position, zoom, background.

#include "core/api/ApiCommon.h"

#include "core/Physics.h"

#include "core/Scene.h"

#include <QDir>

#include <map>

namespace lumen::api {
namespace {

// world.spawn({ name = "Player", x = 10, ... }) -> Entity
int worldSpawn(lua_State* L)
{
    Entity props;   // fill a temporary first so a bad field doesn't leave a half-made entity
    if (!lua_isnoneornil(L, 1)) {
        luaL_checktype(L, 1, LUA_TTABLE);
        lua_pushnil(L);
        while (lua_next(L, 1) != 0) {
            if (lua_type(L, -2) == LUA_TSTRING)
                setEntityField(L, props, lua_tostring(L, -2), lua_gettop(L));
            lua_pop(L, 1);
        }
    }
    Entity& e = world(L).spawn();
    const int id = e.id;
    e = props;
    e.id = id;
    pushEntity(L, id);
    return 1;
}

int worldFind(lua_State* L)
{
    if (const Entity* e = world(L).findByName(checkQString(L, 1)))
        pushEntity(L, e->id);
    else
        lua_pushnil(L);
    return 1;
}

int worldAll(lua_State* L)
{
    const auto& entities = world(L).entities();
    lua_createtable(L, int(entities.size()), 0);
    int i = 1;
    for (const auto& [id, e] : entities) {
        pushEntity(L, id);
        lua_rawseti(L, -2, i++);
    }
    return 1;
}

// world.query(x, y, w?, h?) -> {Entity}: entities in a rectangle, or at a point.
int worldQuery(lua_State* L)
{
    const double x = luaL_checknumber(L, 1);
    const double y = luaL_checknumber(L, 2);
    const double w = luaL_optnumber(L, 3, 0);
    const double h = luaL_optnumber(L, 4, 0);
    pushEntityList(L, physics::query(world(L), QRectF(x, y, w, h)));
    return 1;
}

int worldSetGravity(lua_State* L)
{
    world(L).gravity = QPointF(luaL_checknumber(L, 1), luaL_checknumber(L, 2));
    return 0;
}

int worldGetGravity(lua_State* L)
{
    lua_pushnumber(L, world(L).gravity.x());
    lua_pushnumber(L, world(L).gravity.y());
    return 2;
}

int worldDestroy(lua_State* L)
{
    world(L).destroy(checkEntityId(L, 1));
    return 0;
}

int worldClear(lua_State* L)
{
    world(L).clear();
    return 0;
}

// world.loadScene("scenes/level1.scene") -> {Entity}
int worldLoadScene(lua_State* L)
{
    const QString rel = checkQString(L, 1);
    Scene scene;
    QString error;
    if (!Scene::load(QDir(runtime(L)->projectRoot()).filePath(rel), &scene, &error))
        luaL_error(L, "%s", error.toUtf8().constData());

    // Tree order: a parent is always spawned before its children.
    std::map<int, int> worldId;   // scene id -> world id
    lua_createtable(L, int(scene.entities.size()), 0);
    int i = 1;
    for (const Entity& props : scene.entities) {
        Entity& e = world(L).spawn();
        const int id = e.id;
        worldId[props.id] = id;
        e = props;
        e.id = id;
        auto parent = worldId.find(props.parent);
        e.parent = parent == worldId.end() ? 0 : parent->second;
        pushEntity(L, id);
        lua_rawseti(L, -2, i++);
    }
    return 1;
}

} // namespace

int worldSetCamera(lua_State* L)
{
    world(L).camera = QPointF(luaL_checknumber(L, 1), luaL_checknumber(L, 2));
    world(L).cameraRig.targetId = 0;   // moving the camera by hand stops camera.follow
    return 0;
}

int worldGetCamera(lua_State* L)
{
    lua_pushnumber(L, world(L).camera.x());
    lua_pushnumber(L, world(L).camera.y());
    return 2;
}

int worldSetZoom(lua_State* L)
{
    const double z = luaL_checknumber(L, 1);
    if (z <= 0)
        luaL_error(L, "zoom must be greater than 0");
    world(L).zoom = z;
    return 0;
}

namespace {

int worldSetBackground(lua_State* L)
{
    world(L).background = checkColor(L, 1);
    return 0;
}

} // namespace

void registerWorld(lua_State* L)
{
    static const luaL_Reg lib[] = {
        {"spawn", worldSpawn},
        {"find", worldFind},
        {"all", worldAll},
        {"destroy", worldDestroy},
        {"clear", worldClear},
        {"loadScene", worldLoadScene},
        {"setCamera", worldSetCamera},
        {"getCamera", worldGetCamera},
        {"setZoom", worldSetZoom},
        {"setBackground", worldSetBackground},
        {"query", worldQuery},
        {"setGravity", worldSetGravity},
        {"getGravity", worldGetGravity},
        {nullptr, nullptr},
    };
    luaL_register(L, "world", lib);
    lua_pop(L, 1);
}

} // namespace lumen::api
