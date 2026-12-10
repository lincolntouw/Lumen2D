// Joint library: connect two entities (or an entity and a fixed point in the
// world) with a hinge, rope, spring or weld. Box2D does the work
// (core/PhysicsWorld.cpp); a Luau Joint value is just a handle into it.
//
//   Joint.hinge(door, nil, { x = 100, y = 200 })   -- swings around (100, 200)
//   Joint.rope(lamp, nil, { bx = 300, by = 0 })    -- hangs from (300, 0)
//   Joint.spring(a, b, { stiffness = 3 })
//   Joint.weld(a, b)                               -- glued together
//   Joint.chain(lamp, nil, { bx = 300, by = 0, links = 8 })   -- a swinging chain of links

#include "core/api/ApiCommon.h"

#include "core/GameSession.h"
#include "core/PhysicsWorld.h"

#include <cmath>
#include <cstring>

namespace lumen::api {
namespace {

constexpr const char* JointMeta = "Lumen.Joint";
using Kind = PhysicsWorld::JointKind;

PhysicsWorld& physicsWorld(lua_State* L) { return runtime(L)->session()->physics(); }

} // namespace

void pushJointHandle(lua_State* L, int handle)
{
    int* data = static_cast<int*>(lua_newuserdata(L, sizeof(int)));
    *data = handle;
    luaL_getmetatable(L, JointMeta);
    lua_setmetatable(L, -2);
}

namespace {

void pushJoint(lua_State* L, int handle) { pushJointHandle(L, handle); }

int checkJoint(lua_State* L, int idx) { return *static_cast<int*>(luaL_checkudata(L, idx, JointMeta)); }

const char* kindName(Kind k)
{
    switch (k) {
    case Kind::Hinge:  return "hinge";
    case Kind::Rope:   return "rope";
    case Kind::Spring: return "spring";
    case Kind::Weld:   return "weld";
    }
    return "joint";
}

// Reads options.<key> as a number, if present.
std::optional<double> optField(lua_State* L, int options, const char* key)
{
    if (options == 0)
        return std::nullopt;
    lua_getfield(L, options, key);
    std::optional<double> out;
    if (!lua_isnil(L, -1)) {
        if (!lua_isnumber(L, -1))
            luaL_error(L, "option '%s' must be a number", key);
        out = lua_tonumber(L, -1);
    }
    lua_pop(L, 1);
    return out;
}

bool optBool(lua_State* L, int options, const char* key)
{
    if (options == 0)
        return false;
    lua_getfield(L, options, key);
    const bool b = lua_toboolean(L, -1);
    lua_pop(L, 1);
    return b;
}

QPointF centre(const Entity& e) { return QPointF(e.x + e.w / 2, e.y + e.h / 2); }

// Joint.<kind>(a, b?, options?)
int makeJoint(lua_State* L, Kind kind, const char* fn)
{
    const Entity& a = checkLiveEntity(L, 1);
    const Entity* b = lua_isnoneornil(L, 2) ? nullptr : &checkLiveEntity(L, 2);
    int options = 0;
    if (!lua_isnoneornil(L, 3)) {
        luaL_checktype(L, 3, LUA_TTABLE);
        options = 3;
    }

    PhysicsWorld::JointOptions o;
    o.collide = optBool(L, options, "collide");
    if (kind == Kind::Hinge || kind == Kind::Weld) {
        // One point: where it pivots / where they're glued. Default: a's centre.
        const QPointF c = centre(a);
        o.anchorA = o.anchorB = QPointF(optField(L, options, "x").value_or(c.x()),
                                        optField(L, options, "y").value_or(c.y()));
        o.motorSpeed = optField(L, options, "motorSpeed");
        o.maxTorque = optField(L, options, "maxTorque");
        o.minAngle = optField(L, options, "minAngle");
        o.maxAngle = optField(L, options, "maxAngle");
    } else {
        // Two points: where it attaches to a, and to b (or the world).
        const QPointF ca = centre(a);
        o.anchorA = QPointF(optField(L, options, "ax").value_or(ca.x()), optField(L, options, "ay").value_or(ca.y()));
        const auto bx = optField(L, options, "bx"), by = optField(L, options, "by");
        if (b) {
            const QPointF cb = centre(*b);
            o.anchorB = QPointF(bx.value_or(cb.x()), by.value_or(cb.y()));
        } else if (bx && by) {
            o.anchorB = QPointF(*bx, *by);
        } else {
            luaL_error(L, "Joint.%s(a, nil, options): without a second entity, give the fixed point "
                          "as options.bx and options.by", fn);
        }
        o.length = optField(L, options, "length");
        o.stiffness = optField(L, options, "stiffness").value_or(4);
        o.damping = optField(L, options, "damping").value_or(0.3);
    }

    QString error;
    const int handle = physicsWorld(L).createJoint(world(L), kind, a.id, b ? b->id : 0, o, &error);
    if (!handle)
        luaL_error(L, "Joint.%s: %s", fn, qPrintable(error));
    pushJoint(L, handle);
    return 1;
}

int jointHinge(lua_State* L)  { return makeJoint(L, Kind::Hinge, "hinge"); }
int jointRope(lua_State* L)   { return makeJoint(L, Kind::Rope, "rope"); }
int jointSpring(lua_State* L) { return makeJoint(L, Kind::Spring, "spring"); }
int jointWeld(lua_State* L)   { return makeJoint(L, Kind::Weld, "weld"); }

// Joint.chain(a, b?, options?) -> { links = {Entity}, joints = {Joint} }
// Spawns `links` thin physics boxes from a's anchor (ax, ay) to b's (bx, by),
// or to a fixed point, each hinged to the next at their ends.
int jointChain(lua_State* L)
{
    const Entity& a = checkLiveEntity(L, 1);
    const int aId = a.id;
    const Entity* b = lua_isnoneornil(L, 2) ? nullptr : &checkLiveEntity(L, 2);
    const int bId = b ? b->id : 0;
    int options = 0;
    if (!lua_isnoneornil(L, 3)) {
        luaL_checktype(L, 3, LUA_TTABLE);
        options = 3;
    }
    const QPointF ca = centre(a);
    const QPointF from(optField(L, options, "ax").value_or(ca.x()), optField(L, options, "ay").value_or(ca.y()));
    const auto bx = optField(L, options, "bx"), by = optField(L, options, "by");
    QPointF to;
    if (b) {
        const QPointF cb = centre(*b);
        to = QPointF(bx.value_or(cb.x()), by.value_or(cb.y()));
    } else if (bx && by) {
        to = QPointF(*bx, *by);
    } else {
        luaL_error(L, "Joint.chain(a, nil, options): without a second entity, give the fixed point "
                      "as options.bx and options.by");
    }
    const QPointF span = to - from;
    const double distance = std::hypot(span.x(), span.y());
    if (distance < 2)
        luaL_error(L, "Joint.chain: the two ends are at the same place");
    const double count = optField(L, options, "links").value_or(std::clamp(std::round(distance / 20), 2.0, 40.0));
    if (count < 1 || count > 200)
        luaL_error(L, "Joint.chain: links must be 1 to 200");
    const int n = int(count);
    const double thickness = optField(L, options, "thickness").value_or(6);
    if (thickness <= 0)
        luaL_error(L, "Joint.chain: thickness must be greater than 0");
    QColor color("#9e9e9e");
    if (options) {
        lua_getfield(L, options, "color");
        if (!lua_isnil(L, -1))
            color = checkColor(L, lua_gettop(L));
        lua_pop(L, 1);
    }
    const bool collide = optBool(L, options, "collide");
    const double mass = optField(L, options, "mass").value_or(0.2);   // per link
    if (mass <= 0)
        luaL_error(L, "Joint.chain: mass must be greater than 0");

    GameWorld& w = world(L);
    PhysicsWorld& pw = physicsWorld(L);
    const double length = distance / n;
    const double angle = std::atan2(span.y(), span.x()) * 180 / 3.14159265358979323846;
    std::vector<int> links, joints;
    QString error;
    auto fail = [&]() {
        for (int j : joints) pw.destroyJoint(j);
        for (int id : links) w.destroy(id);
        luaL_error(L, "Joint.chain: %s", qPrintable(error));
    };
    for (int i = 0; i < n; ++i) {
        const QPointF mid = from + span * ((i + 0.5) / n);
        Entity& e = w.spawn();
        e.name = QStringLiteral("ChainLink%1").arg(i + 1);
        e.w = length + thickness * 0.5;   // a little overlap, so there are no gaps when it bends
        e.h = thickness;
        e.x = mid.x() - e.w / 2;
        e.y = mid.y() - e.h / 2;
        e.rotation = angle;
        e.color = color;
        e.physics = true;
        e.solid = !optBool(L, options, "ghost");   // drapes over things (neighbours never collide)
        e.mass = mass;
        e.tags << QStringLiteral("chain");
        links.push_back(e.id);
    }
    PhysicsWorld::JointOptions o;
    o.collide = collide;
    for (int i = 0; i <= n; ++i) {
        // Hinge i joins link i-1 to link i (the ends join a / b).
        const int first = i == 0 ? aId : links[i - 1];
        const int second = i == n ? bId : links[i];
        o.anchorA = o.anchorB = from + span * (double(i) / n);
        // createJoint hinges its first entity around the point; the world (0) can only be second.
        const int handle = second == 0 ? pw.createJoint(w, Kind::Hinge, first, 0, o, &error)
                                       : pw.createJoint(w, Kind::Hinge, second, first, o, &error);
        if (!handle)
            fail();
        joints.push_back(handle);
    }

    lua_createtable(L, 0, 2);
    lua_createtable(L, n, 0);
    for (int i = 0; i < n; ++i) {
        pushEntity(L, links[i]);
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "links");
    lua_createtable(L, int(joints.size()), 0);
    for (size_t i = 0; i < joints.size(); ++i) {
        pushJoint(L, joints[i]);
        lua_rawseti(L, -2, int(i + 1));
    }
    lua_setfield(L, -2, "joints");
    return 1;
}

// Joint.find(name) -> Joint?: a working joint with this name (scene joints
// have the name given in the editor; scripts can set joint.name).
int jointFind(lua_State* L)
{
    const int handle = physicsWorld(L).findJoint(checkQString(L, 1));
    if (handle)
        pushJoint(L, handle);
    else
        lua_pushnil(L);
    return 1;
}

int jointDestroy(lua_State* L)
{
    physicsWorld(L).destroyJoint(checkJoint(L, 1));
    return 0;
}

int jointIndex(lua_State* L)
{
    const int j = checkJoint(L, 1);
    const char* key = luaL_checkstring(L, 2);
    auto is = [key](const char* k) { return std::strcmp(key, k) == 0; };
    PhysicsWorld& pw = physicsWorld(L);

    if (is("destroy"))         lua_pushcfunction(L, jointDestroy, "destroy");
    else if (is("alive"))      lua_pushboolean(L, pw.jointAlive(j));
    else if (is("kind"))       lua_pushstring(L, kindName(pw.jointKind(j)));
    else if (is("angle"))      lua_pushnumber(L, pw.jointAngle(j));
    else if (is("motorSpeed")) lua_pushnumber(L, pw.jointMotorSpeed(j));
    else if (is("length"))     lua_pushnumber(L, pw.jointLength(j));
    else if (is("name"))       pushString(L, pw.jointName(j));
    else                       luaL_error(L, "Joint has no property '%s'", key);
    return 1;
}

int jointNewIndex(lua_State* L)
{
    const int j = checkJoint(L, 1);
    const char* key = luaL_checkstring(L, 2);
    PhysicsWorld& pw = physicsWorld(L);
    if (!pw.jointAlive(j))
        luaL_error(L, "the joint has been destroyed (one of its entities was destroyed, or lost its physics)");
    const Kind kind = pw.jointKind(j);

    if (std::strcmp(key, "motorSpeed") == 0) {
        if (kind != Kind::Hinge)
            luaL_error(L, "only hinges have a motorSpeed");
        pw.setJointMotorSpeed(j, luaL_checknumber(L, 3));
    } else if (std::strcmp(key, "length") == 0) {
        if (kind != Kind::Rope && kind != Kind::Spring)
            luaL_error(L, "only ropes and springs have a length");
        pw.setJointLength(j, luaL_checknumber(L, 3));
    } else if (std::strcmp(key, "name") == 0) {
        pw.setJointName(j, lua_isnil(L, 3) ? QString() : checkQString(L, 3));
    } else if (std::strcmp(key, "alive") == 0 || std::strcmp(key, "kind") == 0 || std::strcmp(key, "angle") == 0) {
        luaL_error(L, "Joint.%s is read-only", key);
    } else {
        luaL_error(L, "Joint has no property '%s'", key);
    }
    return 0;
}

int jointToString(lua_State* L)
{
    const int j = checkJoint(L, 1);
    PhysicsWorld& pw = physicsWorld(L);
    lua_pushfstring(L, "Joint(%s%s)", kindName(pw.jointKind(j)), pw.jointAlive(j) ? "" : ", destroyed");
    return 1;
}

} // namespace

void registerJoint(lua_State* L)
{
    luaL_newmetatable(L, JointMeta);
    lua_pushcfunction(L, jointIndex, "__index");
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, jointNewIndex, "__newindex");
    lua_setfield(L, -2, "__newindex");
    lua_pushcfunction(L, jointToString, "__tostring");
    lua_setfield(L, -2, "__tostring");
    lua_pushstring(L, "Joint");
    lua_setfield(L, -2, "__type");
    lua_pop(L, 1);

    static const luaL_Reg lib[] = {
        {"hinge", jointHinge},
        {"rope", jointRope},
        {"spring", jointSpring},
        {"weld", jointWeld},
        {"chain", jointChain},
        {"find", jointFind},
        {nullptr, nullptr},
    };
    luaL_register(L, "Joint", lib);
    lua_pop(L, 1);
}

} // namespace lumen::api
