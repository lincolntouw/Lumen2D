// Entity userdata: entity.x, entity.color = "red", entity:destroy(), ...
// A Luau Entity value is just an id; every access looks it up in the world,
// so a destroyed entity gives a clear error instead of a crash.

#include "core/api/ApiCommon.h"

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

// Writes one property. `v` is the absolute stack index of the new value.
void setEntityField(lua_State* L, Entity& e, const char* key, int v)
{
    auto is = [key](const char* k) { return std::strcmp(key, k) == 0; };

    if (is("x"))             e.x = luaL_checknumber(L, v);
    else if (is("y"))        e.y = luaL_checknumber(L, v);
    else if (is("w"))        e.w = luaL_checknumber(L, v);
    else if (is("h"))        e.h = luaL_checknumber(L, v);
    else if (is("rotation")) e.rotation = luaL_checknumber(L, v);
    else if (is("z"))        e.z = luaL_checkinteger(L, v);
    else if (is("visible"))  e.visible = luaL_checkboolean(L, v);
    else if (is("name"))     e.name = checkQString(L, v);
    else if (is("image"))    e.image = lua_isnil(L, v) ? QString() : checkQString(L, v);
    else if (is("text"))     e.text = lua_isnil(L, v) ? QString() : checkQString(L, v);
    else if (is("color"))    e.color = checkColor(L, v);
    else if (is("font"))     e.font = lua_isnil(L, v) ? QString() : checkQString(L, v);
    else if (is("textSize")) {
        const double s = luaL_checknumber(L, v);
        if (!(s > 0))
            luaL_error(L, "textSize must be greater than 0 (got %f)", s);
        e.textSize = s;
    }
    else if (is("textColor")) e.textColor = checkColor(L, v);
    else if (is("bold"))      e.bold = luaL_checkboolean(L, v);
    else if (is("italic"))    e.italic = luaL_checkboolean(L, v);
    else if (is("underline")) e.underline = luaL_checkboolean(L, v);
    else if (is("textScaled")) e.textScaled = luaL_checkboolean(L, v);
    else if (is("textWrap"))  e.textWrap = luaL_checkboolean(L, v);
    else if (is("textXAlign") || is("textYAlign")) {
        const bool horizontal = is("textXAlign");
        const QString name = checkQString(L, v);
        if (!parseTextAlign(name, horizontal, horizontal ? &e.textXAlign : &e.textYAlign))
            luaL_error(L, "%s must be %s (got \"%s\")", key, qPrintable(textAlignChoices(horizontal)), qPrintable(name));
    }
    else if (is("solid"))    e.solid = luaL_checkboolean(L, v);
    else if (is("physics"))  e.physics = luaL_checkboolean(L, v);
    else if (is("vx"))       e.vx = luaL_checknumber(L, v);
    else if (is("vy"))       e.vy = luaL_checknumber(L, v);
    else if (is("gravityScale")) e.gravityScale = luaL_checknumber(L, v);
    else if (is("anchored")) e.anchored = luaL_checkboolean(L, v);
    else if (is("friction")) e.friction = std::max(0.0, luaL_checknumber(L, v));
    else if (is("bounciness")) e.bounciness = std::max(0.0, luaL_checknumber(L, v));
    else if (is("angularVelocity")) e.angularVelocity = luaL_checknumber(L, v);
    else if (is("lockRotation")) e.lockRotation = luaL_checkboolean(L, v);
    else if (is("mass")) {
        const double m = luaL_checknumber(L, v);
        if (!(m > 0))
            luaL_error(L, "mass must be greater than 0 (got %f)", m);
        e.mass = m;
    }
    else if (is("folder")) e.folder = luaL_checkboolean(L, v);
    else if (is("parent")) {
        int parent = 0;
        if (!lua_isnil(L, v))
            parent = checkLiveEntity(L, v).id;
        // e.id is 0 while world.spawn{} fills in a new entity: no loop possible.
        if (e.id && parent && (parent == e.id || world(L).isAncestor(e.id, parent)))
            luaL_error(L, "can't make %s a child of its own descendant", qPrintable(e.name));
        e.parent = parent;
    }
    else if (is("id") || is("alive") || is("onGround"))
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
    if (is("applyForce"))  { lua_pushcfunction(L, entityApplyForce, "applyForce"); return 1; }
    if (is("applyImpulse")) { lua_pushcfunction(L, entityApplyImpulse, "applyImpulse"); return 1; }
    if (is("applyTorque")) { lua_pushcfunction(L, entityApplyTorque, "applyTorque"); return 1; }
    if (is("getChildren")) { lua_pushcfunction(L, entityGetChildren, "getChildren"); return 1; }
    if (is("getDescendants")) { lua_pushcfunction(L, entityGetDescendants, "getDescendants"); return 1; }
    if (is("findChild"))   { lua_pushcfunction(L, entityFindChild, "findChild"); return 1; }

    const Entity& e = checkLiveEntity(L, 1);
    if (is("x"))             lua_pushnumber(L, e.x);
    else if (is("y"))        lua_pushnumber(L, e.y);
    else if (is("w"))        lua_pushnumber(L, e.w);
    else if (is("h"))        lua_pushnumber(L, e.h);
    else if (is("rotation")) lua_pushnumber(L, e.rotation);
    else if (is("z"))        lua_pushinteger(L, e.z);
    else if (is("visible"))  lua_pushboolean(L, e.visible);
    else if (is("name"))     pushString(L, e.name);
    else if (is("image"))    pushString(L, e.image);
    else if (is("text"))     pushString(L, e.text);
    else if (is("color"))    pushString(L, e.color.alpha() == 255 ? e.color.name() : e.color.name(QColor::HexArgb));
    else if (is("font"))     pushString(L, e.font);
    else if (is("textSize")) lua_pushnumber(L, e.textSize);
    else if (is("textColor")) pushString(L, e.textColor.alpha() == 255 ? e.textColor.name() : e.textColor.name(QColor::HexArgb));
    else if (is("bold"))      lua_pushboolean(L, e.bold);
    else if (is("italic"))    lua_pushboolean(L, e.italic);
    else if (is("underline")) lua_pushboolean(L, e.underline);
    else if (is("textScaled")) lua_pushboolean(L, e.textScaled);
    else if (is("textWrap"))  lua_pushboolean(L, e.textWrap);
    else if (is("textXAlign")) pushString(L, textAlignName(e.textXAlign, true));
    else if (is("textYAlign")) pushString(L, textAlignName(e.textYAlign, false));
    else if (is("solid"))    lua_pushboolean(L, e.solid);
    else if (is("physics"))  lua_pushboolean(L, e.physics);
    else if (is("vx"))       lua_pushnumber(L, e.vx);
    else if (is("vy"))       lua_pushnumber(L, e.vy);
    else if (is("gravityScale")) lua_pushnumber(L, e.gravityScale);
    else if (is("anchored")) lua_pushboolean(L, e.anchored);
    else if (is("mass"))     lua_pushnumber(L, e.mass);
    else if (is("friction")) lua_pushnumber(L, e.friction);
    else if (is("bounciness")) lua_pushnumber(L, e.bounciness);
    else if (is("angularVelocity")) lua_pushnumber(L, e.angularVelocity);
    else if (is("lockRotation")) lua_pushboolean(L, e.lockRotation);
    else if (is("onGround")) lua_pushboolean(L, e.onGround);
    else if (is("folder"))   lua_pushboolean(L, e.folder);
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
