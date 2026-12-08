// camera library: optional helper on top of world.camera - follow a target,
// bounds and screen shake. GameSession::updateCamera() applies the CameraRig
// once per frame after scripts run.

#include "core/api/ApiCommon.h"

#include <algorithm>

namespace lumen::api {
namespace {

// camera.follow(entity, { smoothing = 0.85, offsetX = 0, offsetY = 0 })
int cameraFollow(lua_State* L)
{
    const Entity& target = checkLiveEntity(L, 1);
    if (!lua_isnoneornil(L, 2))
        luaL_checktype(L, 2, LUA_TTABLE);
    CameraRig& rig = world(L).cameraRig;
    rig.targetId = target.id;
    rig.smoothing = std::clamp(optField(L, 2, "smoothing", 0.0), 0.0, 0.999);
    rig.offset = QPointF(optField(L, 2, "offsetX", 0.0), optField(L, 2, "offsetY", 0.0));
    rig.snapNext = true;   // start centred instead of sliding in from wherever it was
    return 0;
}

int cameraUnfollow(lua_State* L)
{
    world(L).cameraRig.targetId = 0;
    return 0;
}

int cameraTarget(lua_State* L)
{
    const int id = world(L).cameraRig.targetId;
    if (id != 0 && world(L).find(id))
        pushEntity(L, id);
    else
        lua_pushnil(L);
    return 1;
}

int cameraSetBounds(lua_State* L)
{
    CameraRig& rig = world(L).cameraRig;
    rig.bounds = QRectF(luaL_checknumber(L, 1), luaL_checknumber(L, 2),
                        luaL_checknumber(L, 3), luaL_checknumber(L, 4));
    rig.hasBounds = true;
    return 0;
}

int cameraClearBounds(lua_State* L)
{
    world(L).cameraRig.hasBounds = false;
    return 0;
}

int cameraGetZoom(lua_State* L)
{
    lua_pushnumber(L, world(L).zoom);
    return 1;
}

// camera.shake(intensity = 8, duration = 0.3)
int cameraShake(lua_State* L)
{
    CameraRig& rig = world(L).cameraRig;
    rig.shakeIntensity = luaL_optnumber(L, 1, 8.0);
    rig.shakeDuration = std::max(0.0, luaL_optnumber(L, 2, 0.3));
    rig.shakeTimeLeft = rig.shakeDuration;
    return 0;
}

int cameraScreenToWorld(lua_State* L)
{
    const GameWorld& w = world(L);
    const QPointF p = QPointF(luaL_checknumber(L, 1), luaL_checknumber(L, 2)) / w.zoom + w.camera;
    lua_pushnumber(L, p.x());
    lua_pushnumber(L, p.y());
    return 2;
}

int cameraWorldToScreen(lua_State* L)
{
    const GameWorld& w = world(L);
    const QPointF p = (QPointF(luaL_checknumber(L, 1), luaL_checknumber(L, 2)) - w.camera) * w.zoom;
    lua_pushnumber(L, p.x());
    lua_pushnumber(L, p.y());
    return 2;
}

} // namespace

void registerCamera(lua_State* L)
{
    static const luaL_Reg lib[] = {
        {"follow", cameraFollow},
        {"unfollow", cameraUnfollow},
        {"target", cameraTarget},
        {"setPosition", worldSetCamera},   // shared with world.setCamera (World.cpp)
        {"getPosition", worldGetCamera},
        {"setZoom", worldSetZoom},
        {"getZoom", cameraGetZoom},
        {"setBounds", cameraSetBounds},
        {"clearBounds", cameraClearBounds},
        {"shake", cameraShake},
        {"screenToWorld", cameraScreenToWorld},
        {"worldToScreen", cameraWorldToScreen},
        {nullptr, nullptr},
    };
    luaL_register(L, "camera", lib);
    lua_pop(L, 1);
}

} // namespace lumen::api