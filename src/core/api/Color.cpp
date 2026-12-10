// Color library: an immutable colour value.
//
//   Color.new(r, g, b, a?)        components 0..1
//   Color.fromRGB(r, g, b, a?)    components 0..255
//   Color.fromHSV(h, s, v, a?)    components 0..1 (h = 0..1 around the wheel)
//   Color.fromHex("#ff8800")      also "#rgb", "#aarrggbb" and names like "red"
//   c.r c.g c.b c.a               0..1, read-only
//   c:toHex() c:toRGB() c:toHSV() c:lerp(other, t)
//
// Anything that takes a colour (entity.color, world.setBackground, ...) accepts
// a Color or a string, via checkColor().

#include "core/api/ApiCommon.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace lumen::api {

namespace {

struct ColorData { double r, g, b, a; };   // 0..1

ColorData* checkColorData(lua_State* L, int idx)
{
    return static_cast<ColorData*>(luaL_checkudata(L, idx, ColorMeta));
}

// The Color at `idx`, or nullptr if it's something else (no error).
ColorData* toColorData(lua_State* L, int idx)
{
    void* p = lua_touserdata(L, idx);
    if (!p || !lua_getmetatable(L, idx))
        return nullptr;
    luaL_getmetatable(L, ColorMeta);
    const bool isColor = lua_rawequal(L, -1, -2);
    lua_pop(L, 2);
    return isColor ? static_cast<ColorData*>(p) : nullptr;
}

double clamp01(double v) { return std::clamp(v, 0.0, 1.0); }

void pushColorData(lua_State* L, double r, double g, double b, double a)
{
    auto* d = static_cast<ColorData*>(lua_newuserdata(L, sizeof(ColorData)));
    *d = {clamp01(r), clamp01(g), clamp01(b), clamp01(a)};
    luaL_getmetatable(L, ColorMeta);
    lua_setmetatable(L, -2);
}

QColor toQColor(const ColorData& d)
{
    return QColor::fromRgbF(float(d.r), float(d.g), float(d.b), float(d.a));
}

QString hexOf(const ColorData& d)
{
    const QColor c = toQColor(d);
    return c.alpha() == 255 ? c.name() : c.name(QColor::HexArgb);
}

// ---- constructors ----

int colorNew(lua_State* L)
{
    pushColorData(L, luaL_checknumber(L, 1), luaL_checknumber(L, 2), luaL_checknumber(L, 3),
                  luaL_optnumber(L, 4, 1.0));
    return 1;
}

int colorFromRGB(lua_State* L)
{
    pushColorData(L, luaL_checknumber(L, 1) / 255.0, luaL_checknumber(L, 2) / 255.0,
                  luaL_checknumber(L, 3) / 255.0, luaL_optnumber(L, 4, 255.0) / 255.0);
    return 1;
}

int colorFromHSV(lua_State* L)
{
    double h = luaL_checknumber(L, 1);
    h -= std::floor(h);   // wrap, so 1.2 == 0.2
    const QColor c = QColor::fromHsvF(float(h), float(clamp01(luaL_checknumber(L, 2))),
                                      float(clamp01(luaL_checknumber(L, 3))));
    pushColorData(L, c.redF(), c.greenF(), c.blueF(), luaL_optnumber(L, 4, 1.0));
    return 1;
}

int colorFromHex(lua_State* L)
{
    const QColor c(checkQString(L, 1));
    if (!c.isValid())
        luaL_error(L, "invalid color '%s' (use e.g. \"#ff8800\" or \"red\")", lua_tostring(L, 1));
    pushColor(L, c);
    return 1;
}

// ---- methods ----

int colorToHex(lua_State* L)
{
    pushString(L, hexOf(*checkColorData(L, 1)));
    return 1;
}

int colorToRGB(lua_State* L)
{
    const QColor c = toQColor(*checkColorData(L, 1));
    lua_pushinteger(L, c.red());
    lua_pushinteger(L, c.green());
    lua_pushinteger(L, c.blue());
    return 3;
}

int colorToHSV(lua_State* L)
{
    const QColor c = toQColor(*checkColorData(L, 1));
    float h, s, v;
    c.getHsvF(&h, &s, &v);
    lua_pushnumber(L, h < 0 ? 0 : h);   // greys have no hue (-1)
    lua_pushnumber(L, s);
    lua_pushnumber(L, v);
    return 3;
}

int colorLerp(lua_State* L)
{
    const ColorData a = *checkColorData(L, 1);
    const ColorData b = *checkColorData(L, 2);
    const double t = luaL_checknumber(L, 3);
    pushColorData(L, a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t,
                  a.a + (b.a - a.a) * t);
    return 1;
}

// ---- metamethods ----

int colorIndex(lua_State* L)
{
    const ColorData* d = checkColorData(L, 1);
    const char* key = luaL_checkstring(L, 2);
    auto is = [key](const char* k) { return std::strcmp(key, k) == 0; };

    if (is("r"))      lua_pushnumber(L, d->r);
    else if (is("g")) lua_pushnumber(L, d->g);
    else if (is("b")) lua_pushnumber(L, d->b);
    else if (is("a")) lua_pushnumber(L, d->a);
    else if (is("toHex")) lua_pushcfunction(L, colorToHex, "toHex");
    else if (is("toRGB")) lua_pushcfunction(L, colorToRGB, "toRGB");
    else if (is("toHSV")) lua_pushcfunction(L, colorToHSV, "toHSV");
    else if (is("lerp"))  lua_pushcfunction(L, colorLerp, "lerp");
    else luaL_error(L, "Color has no member '%s'", key);
    return 1;
}

int colorNewIndex(lua_State* L)
{
    luaL_error(L, "Colors can't be changed; make a new one (e.g. Color.fromRGB(...))");
    return 0;
}

int colorToString(lua_State* L)
{
    pushString(L, QStringLiteral("Color(%1)").arg(hexOf(*checkColorData(L, 1))));
    return 1;
}

int colorEq(lua_State* L)
{
    lua_pushboolean(L, toQColor(*checkColorData(L, 1)).rgba() == toQColor(*checkColorData(L, 2)).rgba());
    return 1;
}

} // namespace

void pushColor(lua_State* L, const QColor& c)
{
    pushColorData(L, c.redF(), c.greenF(), c.blueF(), c.alphaF());
}

QColor checkColor(lua_State* L, int idx)
{
    if (const ColorData* d = toColorData(L, idx))
        return toQColor(*d);
    const QColor c(checkQString(L, idx));
    if (!c.isValid())
        luaL_error(L, "invalid color '%s' (use e.g. \"#ff8800\", \"red\" or a Color)", lua_tostring(L, idx));
    return c;
}

bool isColor(lua_State* L, int idx)
{
    return toColorData(L, idx) != nullptr;
}

void registerColor(lua_State* L)
{
    luaL_newmetatable(L, ColorMeta);
    lua_pushcfunction(L, colorIndex, "__index");
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, colorNewIndex, "__newindex");
    lua_setfield(L, -2, "__newindex");
    lua_pushcfunction(L, colorToString, "__tostring");
    lua_setfield(L, -2, "__tostring");
    lua_pushcfunction(L, colorEq, "__eq");
    lua_setfield(L, -2, "__eq");
    lua_pushstring(L, "Color");
    lua_setfield(L, -2, "__type");   // typeof(c) == "Color"
    lua_pop(L, 1);

    static const luaL_Reg lib[] = {
        {"new", colorNew},
        {"fromRGB", colorFromRGB},
        {"fromHSV", colorFromHSV},
        {"fromHex", colorFromHex},
        {nullptr, nullptr},
    };
    luaL_register(L, "Color", lib);
    lua_pop(L, 1);
}

} // namespace lumen::api
