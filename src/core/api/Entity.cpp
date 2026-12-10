// Entity userdata: entity.x, entity.color = "red", entity:destroy(), ...
// A Luau Entity value is just an id; every access looks it up in the world,
// so a destroyed entity gives a clear error instead of a crash.

#include "core/api/ApiCommon.h"

#include "core/EntityClass.h"

#include "core/EntityProperties.h"
#include "core/GameSession.h"
#include "core/Physics.h"
#include "core/PhysicsWorld.h"

#include <optional>

#include <cstring>

namespace lumen::api {

void pushEntity(lua_State* L, int id)
{
    int* data = static_cast<int*>(lua_newuserdata(L, sizeof(int)));
    *data = id;
    luaL_getmetatable(L, EntityMeta);
    lua_setmetatable(L, -2);
}

void pushEntityList(lua_State* L, const std::vector<const Entity*>& list)
{
    lua_createtable(L, int(list.size()), 0);
    for (size_t i = 0; i < list.size(); ++i) {
        pushEntity(L, list[i]->id);
        lua_rawseti(L, -2, int(i + 1));
    }
}

int checkEntityId(lua_State* L, int idx)
{
    return *static_cast<int*>(luaL_checkudata(L, idx, EntityMeta));
}

Entity& checkLiveEntity(lua_State* L, int idx)
{
    const int id = checkEntityId(L, idx);
    Entity* e = world(L).find(id);
    if (!e)
        luaL_error(L, "entity #%d has been destroyed", id);
    return *e;
}

namespace {

// entity.points = { {0.5, 0}, {1, 1}, {0, 1} }  (or {x = 0.5, y = 0} pairs; nil = none)
QList<QPointF> checkPoints(lua_State* L, int v)
{
    QList<QPointF> pts;
    if (lua_isnil(L, v))
        return pts;
    luaL_checktype(L, v, LUA_TTABLE);
    const int n = lua_objlen(L, v);
    for (int i = 1; i <= n; ++i) {
        lua_rawgeti(L, v, i);
        const int item = lua_gettop(L);
        if (!lua_istable(L, item))
            luaL_error(L, "points[%d] must be a pair like {0.5, 0}", i);
        lua_rawgeti(L, item, 1);
        lua_rawgeti(L, item, 2);
        if (lua_isnil(L, -2)) {   // {x = .., y = ..}
            lua_pop(L, 2);
            lua_getfield(L, item, "x");
            lua_getfield(L, item, "y");
        }
        if (!lua_isnumber(L, -2) || !lua_isnumber(L, -1))
            luaL_error(L, "points[%d] must be a pair of numbers like {0.5, 0}", i);
        pts << QPointF(lua_tonumber(L, -2), lua_tonumber(L, -1));
        lua_pop(L, 3);
    }
    QList<QPointF> checked;
    const QString error = parsePoints(pointsToText(pts), &checked);
    if (!error.isEmpty())
        luaL_error(L, "%s", qPrintable(error));
    return checked;
}

// entity.tags = { "enemy", "flying" } (nil = none)
QStringList checkTags(lua_State* L, int v)
{
    QStringList tags;
    if (lua_isnil(L, v))
        return tags;
    luaL_checktype(L, v, LUA_TTABLE);
    const int n = lua_objlen(L, v);
    for (int i = 1; i <= n; ++i) {
        lua_rawgeti(L, v, i);
        if (lua_type(L, -1) != LUA_TSTRING)
            luaL_error(L, "tags[%d] must be a string", i);
        const QString t = QString::fromUtf8(lua_tostring(L, -1)).trimmed();
        if (const QString err = checkTag(t); !err.isEmpty())
            luaL_error(L, "%s", qPrintable(err));
        if (!tags.contains(t))
            tags << t;
        lua_pop(L, 1);
    }
    return tags;
}

} // namespace

// Writes one property. `v` is the absolute stack index of the new value.
// Plain properties come from the shared table (core/EntityProperties.cpp).
void setEntityField(lua_State* L, Entity& e, const char* key, int v)
{
    if (const EntityProperty* p = findEntityProperty(key)) {
        switch (p->type) {
        case EntityProperty::Number: {
            const double d = luaL_checknumber(L, v);
            if (p->limit == EntityProperty::Positive && !(d > 0))
                luaL_error(L, "%s must be greater than 0 (got %f)", key, d);
            e.*(p->number) = p->clampNumber(d);
            break;
        }
        case EntityProperty::Integer: e.*(p->integer) = luaL_checkinteger(L, v); break;
        case EntityProperty::Bool:    e.*(p->flag) = luaL_checkboolean(L, v); break;
        case EntityProperty::Color:   e.*(p->color) = checkColor(L, v); break;
        case EntityProperty::Text:
            if (p->limit == EntityProperty::NotEmpty)
                e.*(p->text) = checkQString(L, v);
            else
                e.*(p->text) = lua_isnil(L, v) ? QString() : checkQString(L, v);
            break;
        // Enum.XAlignment.Left/Center/Right and Enum.YAlignment.Top/Center/Bottom
        // have values 0/1/2, the same as TextAlign::Start/Center/End.
        case EntityProperty::XAlign: e.*(p->align) = TextAlign(checkEnumItem(L, v, EnumId::XAlignment, key)); break;
        case EntityProperty::YAlign: e.*(p->align) = TextAlign(checkEnumItem(L, v, EnumId::YAlignment, key)); break;
        case EntityProperty::Shape:  e.*(p->shape) = EntityShape(checkEnumItem(L, v, EnumId::Shape, key)); break;
        case EntityProperty::Points: e.*(p->points) = checkPoints(L, v); break;
        case EntityProperty::Tags:   e.*(p->tags) = checkTags(L, v); break;
        }
        return;
    }
    if (std::strcmp(key, "parent") == 0) {
        int parent = 0;
        if (!lua_isnil(L, v))
            parent = checkLiveEntity(L, v).id;
        // e.id is 0 while world.spawn{} fills in a new entity: no loop possible.
        if (e.id && parent && (parent == e.id || world(L).isAncestor(e.id, parent)))
            luaL_error(L, "can't make %s a child of its own descendant", qPrintable(e.name));
        e.parent = parent;
    }
    else if (std::strcmp(key, "className") == 0) {
        // Picked when it's made: world.spawn({ className = "Sensor" }). Read-only after.
        EntityClass c;
        if (e.id)
            luaL_error(L, "Entity.className is read-only (set it in world.spawn)");
        if (!parseClass(checkQString(L, v), &c))
            luaL_error(L, "className must be one of %s", qPrintable(classNames().join(", ")));
        const Entity defaults = makeEntity(c);
        reclass(e, c);
        if (c == EntityClass::Sensor && e.color == Entity().color)
            e.color = defaults.color;   // see-through, unless the script picks a colour
    }
    else if (std::strcmp(key, "id") == 0 || std::strcmp(key, "alive") == 0 || std::strcmp(key, "onGround") == 0)
        luaL_error(L, "Entity.%s is read-only", key);
    else
        luaL_error(L, "Entity has no property '%s'", key);
}

namespace {

int entityDestroy(lua_State* L)
{
    world(L).destroy(checkEntityId(L, 1));
    return 0;
}

// entity:overlaps(other) -> boolean
int entityOverlaps(lua_State* L)
{
    const Entity& a = checkLiveEntity(L, 1);
    const Entity& b = checkLiveEntity(L, 2);
    lua_pushboolean(L, a.id != b.id && physics::overlaps(a, b));
    return 1;
}

// entity:overlapping() -> {Entity}
int entityOverlapping(lua_State* L)
{
    const Entity& e = checkLiveEntity(L, 1);
    pushEntityList(L, physics::overlapping(world(L), e));
    return 1;
}

// entity:getChildren() -> {Entity}
int entityGetChildren(lua_State* L)
{
    const Entity& e = checkLiveEntity(L, 1);
    pushEntityList(L, world(L).children(e.id));
    return 1;
}

void collectDescendants(const GameWorld& w, int id, std::vector<const Entity*>& out)
{
    for (const Entity* c : w.children(id)) {
        out.push_back(c);
        collectDescendants(w, c->id, out);
    }
}

// entity:getDescendants() -> {Entity}: children, their children, ...
int entityGetDescendants(lua_State* L)
{
    const Entity& e = checkLiveEntity(L, 1);
    std::vector<const Entity*> out;
    collectDescendants(world(L), e.id, out);
    pushEntityList(L, out);
    return 1;
}

// entity:findChild(name, recursive?) -> Entity?
int entityFindChild(lua_State* L)
{
    const Entity& e = checkLiveEntity(L, 1);
    const QString name = checkQString(L, 2);
    std::vector<const Entity*> candidates;
    if (lua_toboolean(L, 3))
        collectDescendants(world(L), e.id, candidates);
    else
        candidates = world(L).children(e.id);
    for (const Entity* c : candidates)
        if (c->name == name) {
            pushEntity(L, c->id);
            return 1;
        }
    lua_pushnil(L);
    return 1;
}

// entity:addTag(tag) / removeTag(tag) / hasTag(tag)
QString checkTagArg(lua_State* L, int idx)
{
    const QString t = checkQString(L, idx).trimmed();
    if (const QString err = checkTag(t); !err.isEmpty())
        luaL_error(L, "%s", qPrintable(err));
    return t;
}

int entityAddTag(lua_State* L)
{
    Entity& e = checkLiveEntity(L, 1);
    const QString t = checkTagArg(L, 2);
    if (!e.tags.contains(t))
        e.tags << t;
    return 0;
}

int entityRemoveTag(lua_State* L)
{
    Entity& e = checkLiveEntity(L, 1);
    e.tags.removeAll(checkQString(L, 2).trimmed());
    return 0;
}

int entityHasTag(lua_State* L)
{
    const Entity& e = checkLiveEntity(L, 1);
    lua_pushboolean(L, e.tags.contains(checkQString(L, 2).trimmed()));
    return 1;
}

// entity:burst(options?): particles from its centre (see world.burst)
int entityBurst(lua_State* L)
{
    const Entity& e = checkLiveEntity(L, 1);
    const BurstOptions o = checkBurstOptions(L, 2, QPointF(e.x + e.w / 2, e.y + e.h / 2), e.screenSpace);
    lua_pushinteger(L, world(L).particles.burst(o));
    return 1;
}

// sensor:onSensorEnter(fn(other)) / onSensorExit(fn(other)): Box2D tells us,
// so there's no per-frame overlap check. Only bodies (solid, physics or
// anchored entities) are noticed.
int addSensorHandler(lua_State* L, bool exit)
{
    const Entity& e = checkLiveEntity(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    if (!e.sensor)
        luaL_error(L, "%s isn't a sensor: make it with className = \"Sensor\" (or sensor = true)", qPrintable(e.name));
    runtime(L)->addSensorCallback(e.id, lua_ref(L, 2), exit);
    return 0;
}
int entityOnSensorEnter(lua_State* L) { return addSensorHandler(L, false); }
int entityOnSensorExit(lua_State* L) { return addSensorHandler(L, true); }

// entity:onTouch(fn(other)) / entity:onTouchEnd(fn(other))
int entityOnTouch(lua_State* L)
{
    const Entity& e = checkLiveEntity(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    runtime(L)->addTouchCallback(e.id, lua_ref(L, 2), false);
    return 0;
}

int entityOnTouchEnd(lua_State* L)
{
    const Entity& e = checkLiveEntity(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    runtime(L)->addTouchCallback(e.id, lua_ref(L, 2), true);
    return 0;
}

// entity:onCollide(fn(other, info)): physics impacts, with speed and direction.
int entityOnCollide(lua_State* L)
{
    const Entity& e = checkLiveEntity(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    runtime(L)->addCollideCallback(e.id, lua_ref(L, 2));
    return 0;
}

PhysicsWorld& physicsWorld(lua_State* L) { return runtime(L)->session()->physics(); }

// Optional point arguments (x, y) at idx, idx+1.
std::optional<QPointF> optPoint(lua_State* L, int idx)
{
    if (lua_isnoneornil(L, idx))
        return std::nullopt;
    return QPointF(luaL_checknumber(L, idx), luaL_checknumber(L, idx + 1));
}

// entity:applyForce(fx, fy, x?, y?): a push for this frame (call every frame for a steady push).
int entityApplyForce(lua_State* L)
{
    const Entity& e = checkLiveEntity(L, 1);
    QString error;
    const QPointF f(luaL_checknumber(L, 2), luaL_checknumber(L, 3));
    if (!physicsWorld(L).applyForce(world(L), e.id, f, optPoint(L, 4), &error))
        luaL_error(L, "applyForce: %s", qPrintable(error));
    return 0;
}

// entity:applyImpulse(ix, iy, x?, y?): an instant kick (changes velocity by impulse / mass).
int entityApplyImpulse(lua_State* L)
{
    const Entity& e = checkLiveEntity(L, 1);
    QString error;
    const QPointF i(luaL_checknumber(L, 2), luaL_checknumber(L, 3));
    if (!physicsWorld(L).applyImpulse(world(L), e.id, i, optPoint(L, 4), &error))
        luaL_error(L, "applyImpulse: %s", qPrintable(error));
    return 0;
}

// entity:applyTorque(t): a twist for this frame.
int entityApplyTorque(lua_State* L)
{
    const Entity& e = checkLiveEntity(L, 1);
    QString error;
    if (!physicsWorld(L).applyTorque(world(L), e.id, luaL_checknumber(L, 2), &error))
        luaL_error(L, "applyTorque: %s", qPrintable(error));
    return 0;
}

int entityIndex(lua_State* L)
{
    const int id = checkEntityId(L, 1);
    const char* key = luaL_checkstring(L, 2);
    auto is = [key](const char* k) { return std::strcmp(key, k) == 0; };

    // These work even after the entity is destroyed.
    if (is("id"))      { lua_pushinteger(L, id); return 1; }
    if (is("alive"))   { lua_pushboolean(L, world(L).find(id) != nullptr); return 1; }
    if (is("destroy")) { lua_pushcfunction(L, entityDestroy, "destroy"); return 1; }
    if (is("overlaps"))    { lua_pushcfunction(L, entityOverlaps, "overlaps"); return 1; }
    if (is("overlapping")) { lua_pushcfunction(L, entityOverlapping, "overlapping"); return 1; }
    if (is("onTouch"))     { lua_pushcfunction(L, entityOnTouch, "onTouch"); return 1; }
    if (is("onTouchEnd"))  { lua_pushcfunction(L, entityOnTouchEnd, "onTouchEnd"); return 1; }
    if (is("onCollide"))   { lua_pushcfunction(L, entityOnCollide, "onCollide"); return 1; }
    if (is("onSensorEnter")) { lua_pushcfunction(L, entityOnSensorEnter, "onSensorEnter"); return 1; }
    if (is("onSensorExit"))  { lua_pushcfunction(L, entityOnSensorExit, "onSensorExit"); return 1; }
    if (is("addTag"))      { lua_pushcfunction(L, entityAddTag, "addTag"); return 1; }
    if (is("removeTag"))   { lua_pushcfunction(L, entityRemoveTag, "removeTag"); return 1; }
    if (is("hasTag"))      { lua_pushcfunction(L, entityHasTag, "hasTag"); return 1; }
    if (is("burst"))       { lua_pushcfunction(L, entityBurst, "burst"); return 1; }
    if (is("applyForce"))  { lua_pushcfunction(L, entityApplyForce, "applyForce"); return 1; }
    if (is("applyImpulse")) { lua_pushcfunction(L, entityApplyImpulse, "applyImpulse"); return 1; }
    if (is("applyTorque")) { lua_pushcfunction(L, entityApplyTorque, "applyTorque"); return 1; }
    if (is("getChildren")) { lua_pushcfunction(L, entityGetChildren, "getChildren"); return 1; }
    if (is("getDescendants")) { lua_pushcfunction(L, entityGetDescendants, "getDescendants"); return 1; }
    if (is("findChild"))   { lua_pushcfunction(L, entityFindChild, "findChild"); return 1; }

    const Entity& e = checkLiveEntity(L, 1);
    if (const EntityProperty* p = findEntityProperty(key)) {
        switch (p->type) {
        case EntityProperty::Number:  lua_pushnumber(L, e.*(p->number)); break;
        case EntityProperty::Integer: lua_pushinteger(L, e.*(p->integer)); break;
        case EntityProperty::Bool:    lua_pushboolean(L, e.*(p->flag)); break;
        case EntityProperty::Text:    pushString(L, e.*(p->text)); break;
        case EntityProperty::Color:   pushString(L, colorToText(e.*(p->color))); break;
        case EntityProperty::XAlign:  pushEnumItem(L, EnumId::XAlignment, int(e.*(p->align))); break;
        case EntityProperty::YAlign:  pushEnumItem(L, EnumId::YAlignment, int(e.*(p->align))); break;
        case EntityProperty::Shape:   pushEnumItem(L, EnumId::Shape, int(e.*(p->shape))); break;
        case EntityProperty::Points:
            lua_createtable(L, int((e.*(p->points)).size()), 0);
            for (int i = 0; i < (e.*(p->points)).size(); ++i) {
                const QPointF pt = (e.*(p->points))[i];
                lua_createtable(L, 2, 0);
                lua_pushnumber(L, pt.x());
                lua_rawseti(L, -2, 1);
                lua_pushnumber(L, pt.y());
                lua_rawseti(L, -2, 2);
                lua_rawseti(L, -2, i + 1);
            }
            break;
        case EntityProperty::Tags: {
            const QStringList& tags = e.*(p->tags);
            lua_createtable(L, int(tags.size()), 0);
            for (int i = 0; i < tags.size(); ++i) {
                pushString(L, tags[i]);
                lua_rawseti(L, -2, i + 1);
            }
            break;
        }
        }
    }
    else if (is("onGround")) lua_pushboolean(L, e.onGround);
    else if (is("className")) pushString(L, className(classOf(e)));
    else if (is("parent")) {
        if (e.parent && world(L).find(e.parent)) pushEntity(L, e.parent);
        else lua_pushnil(L);
    }
    else                     luaL_error(L, "Entity has no property '%s'", key);
    return 1;
}

int entityNewIndex(lua_State* L)
{
    Entity& e = checkLiveEntity(L, 1);
    setEntityField(L, e, luaL_checkstring(L, 2), 3);
    return 0;
}

int entityToString(lua_State* L)
{
    const int id = checkEntityId(L, 1);
    const Entity* e = world(L).find(id);
    pushString(L, e ? QStringLiteral("Entity(%1)").arg(e->name)
                    : QStringLiteral("Entity(#%1, destroyed)").arg(id));
    return 1;
}

int entityEq(lua_State* L)
{
    lua_pushboolean(L, checkEntityId(L, 1) == checkEntityId(L, 2));
    return 1;
}

} // namespace

void registerEntity(lua_State* L)
{
    luaL_newmetatable(L, EntityMeta);
    lua_pushcfunction(L, entityIndex, "__index");
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, entityNewIndex, "__newindex");
    lua_setfield(L, -2, "__newindex");
    lua_pushcfunction(L, entityToString, "__tostring");
    lua_setfield(L, -2, "__tostring");
    lua_pushcfunction(L, entityEq, "__eq");
    lua_setfield(L, -2, "__eq");
    lua_pushstring(L, "Entity");
    lua_setfield(L, -2, "__type");   // typeof(e) == "Entity"
    lua_pop(L, 1);
}

} // namespace lumen::api
