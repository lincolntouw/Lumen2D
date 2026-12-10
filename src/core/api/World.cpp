// world library: entities, scenes, camera position, zoom, background.

#include "core/api/ApiCommon.h"

#include "core/GameSession.h"
#include "core/LogBus.h"
#include "core/PhysicsWorld.h"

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

} // namespace

BurstOptions checkBurstOptions(lua_State* L, int idx, QPointF at, bool screenSpace)
{
    BurstOptions o;
    o.at = at;
    o.screenSpace = screenSpace;
    if (lua_isnoneornil(L, idx))
        return o;
    luaL_checktype(L, idx, LUA_TTABLE);
    auto number = [&](const char* key, double& out) {
        lua_getfield(L, idx, key);
        if (!lua_isnil(L, -1)) {
            if (!lua_isnumber(L, -1))
                luaL_error(L, "burst: %s must be a number", key);
            out = lua_tonumber(L, -1);
        }
        lua_pop(L, 1);
    };
    auto flag = [&](const char* key, bool& out) {
        lua_getfield(L, idx, key);
        if (!lua_isnil(L, -1))
            out = lua_toboolean(L, -1);
        lua_pop(L, 1);
    };
    double x = at.x(), y = at.y(), count = o.count;
    number("x", x);
    number("y", y);
    o.at = QPointF(x, y);
    number("count", count);
    if (count < 0 || count > ParticleSystem::MaxParticles)
        luaL_error(L, "burst: count must be 0 to %d", ParticleSystem::MaxParticles);
    o.count = int(count);
    number("speed", o.speed);
    number("angle", o.angle);
    number("spread", o.spread);
    number("life", o.life);
    number("size", o.size);
    number("endSize", o.endSize);
    number("gravity", o.gravity);
    number("drag", o.drag);
    flag("fade", o.fade);
    flag("screenSpace", o.screenSpace);
    if (o.life <= 0)
        luaL_error(L, "burst: life must be greater than 0");

    // color: one colour, or a list to pick from at random.
    lua_getfield(L, idx, "color");
    const int c = lua_gettop(L);
    if (lua_istable(L, c)) {
        o.colors.clear();
        const int n = lua_objlen(L, c);
        for (int i = 1; i <= n; ++i) {
            lua_rawgeti(L, c, i);
            o.colors << checkColor(L, lua_gettop(L));
            lua_pop(L, 1);
        }
        if (o.colors.isEmpty())
            luaL_error(L, "burst: color is an empty list");
    } else if (!lua_isnil(L, c)) {
        o.colors = {checkColor(L, c)};
    }
    lua_pop(L, 1);
    lua_getfield(L, idx, "endColor");
    if (!lua_isnil(L, -1))
        o.endColor = checkColor(L, lua_gettop(L));
    lua_pop(L, 1);
    lua_getfield(L, idx, "shape");
    if (!lua_isnil(L, -1)) {
        const QString shape = checkQString(L, lua_gettop(L)).toLower();
        if (shape != "circle" && shape != "square")
            luaL_error(L, "burst: shape must be \"circle\" or \"square\"");
        o.square = shape == "square";
    }
    lua_pop(L, 1);
    return o;
}

namespace {

// world.burst({ x, y, count, color, ... }) -> number of particles made
int worldBurst(lua_State* L)
{
    luaL_checktype(L, 1, LUA_TTABLE);
    lua_getfield(L, 1, "x");
    lua_getfield(L, 1, "y");
    if (!lua_isnumber(L, -2) || !lua_isnumber(L, -1))
        luaL_error(L, "world.burst needs x and y (or use entity:burst for its centre)");
    lua_pop(L, 2);
    const BurstOptions o = checkBurstOptions(L, 1, {}, false);
    lua_pushinteger(L, world(L).particles.burst(o));
    return 1;
}

// world.findTagged(tag) -> {Entity}, in spawn order
int worldFindTagged(lua_State* L)
{
    const QString tag = checkQString(L, 1).trimmed();
    std::vector<const Entity*> found;
    for (const auto& [id, e] : world(L).entities())
        if (e.tags.contains(tag))
            found.push_back(&e);
    pushEntityList(L, found);
    return 1;
}

// world.findFirstTagged(tag) -> Entity?
int worldFindFirstTagged(lua_State* L)
{
    const QString tag = checkQString(L, 1).trimmed();
    for (const auto& [id, e] : world(L).entities())
        if (e.tags.contains(tag)) {
            pushEntity(L, id);
            return 1;
        }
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

// world.setFallenHeight(y?): bodies below y are destroyed; nil turns it off.
int worldSetFallenHeight(lua_State* L)
{
    if (lua_isnoneornil(L, 1))
        world(L).fallenHeight.reset();
    else
        world(L).fallenHeight = luaL_checknumber(L, 1);
    return 0;
}

int worldGetFallenHeight(lua_State* L)
{
    if (world(L).fallenHeight)
        lua_pushnumber(L, *world(L).fallenHeight);
    else
        lua_pushnil(L);
    return 1;
}

// world.setYSort(on): top-down / 2.5D drawing, lower entities in front (same z).
int worldSetYSort(lua_State* L)
{
    luaL_checktype(L, 1, LUA_TBOOLEAN);
    world(L).ySort = lua_toboolean(L, 1);
    return 0;
}

int worldGetYSort(lua_State* L)
{
    lua_pushboolean(L, world(L).ySort);
    return 1;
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
    const auto fallen = world(L).fallenHeight;   // project settings: survive clearing
    const bool ySort = world(L).ySort;
    world(L).clear();
    world(L).fallenHeight = fallen;
    world(L).ySort = ySort;
    return 0;
}

// world.loadScene("scenes/level1.scene") -> {Entity}, {Joint}
int worldLoadScene(lua_State* L)
{
    const QString rel = checkQString(L, 1);
    Scene scene;
    QString error;
    if (!Scene::load(QDir(runtime(L)->projectRoot()).filePath(rel), &scene, &error))
        luaL_error(L, "%s", error.toUtf8().constData());

    const SpawnedScene spawned = scene.spawnInto(world(L), runtime(L)->session()->physics());
    for (const QString& e : spawned.errors)
        log().warning(e);
    lua_createtable(L, int(spawned.entities.size()), 0);
    for (size_t i = 0; i < spawned.entities.size(); ++i) {
        pushEntity(L, spawned.entities[i]);
        lua_rawseti(L, -2, int(i) + 1);
    }
    lua_createtable(L, int(spawned.joints.size()), 0);
    for (size_t i = 0; i < spawned.joints.size(); ++i) {
        pushJointHandle(L, spawned.joints[i]);
        lua_rawseti(L, -2, int(i) + 1);
    }
    return 2;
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

// Options table at idx (may be nil): { ignore = Entity | {Entity}, sensors = bool }
PhysicsWorld::RayOptions rayOptions(lua_State* L, int idx, bool all)
{
    PhysicsWorld::RayOptions o;
    o.all = all;
    if (lua_isnoneornil(L, idx))
        return o;
    luaL_checktype(L, idx, LUA_TTABLE);
    lua_getfield(L, idx, "sensors");
    o.sensors = lua_toboolean(L, -1);
    lua_pop(L, 1);
    lua_getfield(L, idx, "ignore");
    const int ignore = lua_gettop(L);
    if (lua_isuserdata(L, ignore)) {
        o.ignore.insert(checkEntityId(L, ignore));
    } else if (lua_istable(L, ignore)) {
        const int n = lua_objlen(L, ignore);
        for (int i = 1; i <= n; ++i) {
            lua_rawgeti(L, ignore, i);
            o.ignore.insert(checkEntityId(L, -1));
            lua_pop(L, 1);
        }
    } else if (!lua_isnil(L, ignore)) {
        luaL_error(L, "raycast: ignore must be an Entity or a list of entities");
    }
    lua_pop(L, 1);
    return o;
}

void pushRayHit(lua_State* L, const PhysicsWorld::RayHit& h)
{
    lua_createtable(L, 0, 7);
    pushEntity(L, h.entity);
    lua_setfield(L, -2, "entity");
    lua_pushnumber(L, h.point.x());
    lua_setfield(L, -2, "x");
    lua_pushnumber(L, h.point.y());
    lua_setfield(L, -2, "y");
    lua_pushnumber(L, h.normal.x());
    lua_setfield(L, -2, "normalX");
    lua_pushnumber(L, h.normal.y());
    lua_setfield(L, -2, "normalY");
    lua_pushnumber(L, h.distance);
    lua_setfield(L, -2, "distance");
    lua_pushnumber(L, h.fraction);
    lua_setfield(L, -2, "fraction");
}

std::vector<PhysicsWorld::RayHit> castRay(lua_State* L, bool all)
{
    const QPointF from(luaL_checknumber(L, 1), luaL_checknumber(L, 2));
    const QPointF to(luaL_checknumber(L, 3), luaL_checknumber(L, 4));
    const PhysicsWorld::RayOptions o = rayOptions(L, 5, all);
    return runtime(L)->session()->physics().raycast(world(L), from, to, o);
}

// world.raycast(fromX, fromY, toX, toY, options?) -> RaycastHit?
int worldRaycast(lua_State* L)
{
    const auto hits = castRay(L, false);
    if (hits.empty())
        lua_pushnil(L);
    else
        pushRayHit(L, hits.front());
    return 1;
}

// world.raycastAll(fromX, fromY, toX, toY, options?) -> {RaycastHit}, nearest first
int worldRaycastAll(lua_State* L)
{
    const auto hits = castRay(L, true);
    lua_createtable(L, int(hits.size()), 0);
    for (size_t i = 0; i < hits.size(); ++i) {
        pushRayHit(L, hits[i]);
        lua_rawseti(L, -2, int(i + 1));
    }
    return 1;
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
        {"raycast", worldRaycast},
        {"findTagged", worldFindTagged},
        {"setFallenHeight", worldSetFallenHeight},
        {"getFallenHeight", worldGetFallenHeight},
        {"setYSort", worldSetYSort},
        {"getYSort", worldGetYSort},
        {"findFirstTagged", worldFindFirstTagged},
        {"burst", worldBurst},
        {"raycastAll", worldRaycastAll},
        {nullptr, nullptr},
    };
    luaL_register(L, "world", lib);
    lua_pop(L, 1);
}

} // namespace lumen::api
