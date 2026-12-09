// Enum: named choices for properties, Roblox style.
//   entity.textXAlign = Enum.XAlignment.Left
//   print(entity.textXAlign.Name)                 --> Left
//   for _, item in Enum.YAlignment:GetEnumItems() do ... end
//
// `Enum` is a read-only global; `Enum.XAlignment` is an enum (typeof "Enum");
// `Enum.XAlignment.Left` is an EnumItem (typeof "EnumItem") with Name, Value
// and EnumType. Items are compared with ==. To add an enum: add it to
// enumDefs() and EnumId (ApiCommon.h), then declare it in lumen.d.luau.

#include "core/api/ApiCommon.h"

#include <QStringList>

#include <cstring>

namespace lumen::api {

namespace {

constexpr const char* EnumsMeta = "Lumen.Enums";   // the global `Enum`
constexpr const char* EnumMeta = "Lumen.Enum";     // Enum.XAlignment
constexpr const char* EnumItemMeta = "Lumen.EnumItem";

struct EnumDef
{
    const char* name;
    std::vector<const char*> items;   // value = index
};

const std::vector<EnumDef>& enumDefs()
{
    // Same order as EnumId.
    static const std::vector<EnumDef> defs = {
        {"XAlignment", {"Left", "Center", "Right"}},
        {"YAlignment", {"Top", "Center", "Bottom"}},
        {"Shape", {"Box", "Circle", "Polygon"}},
        // Same order as WidgetKind in api/Widget.cpp.
        {"Widget", {"Label", "Button", "TextBox", "CheckBox", "Slider", "ProgressBar", "Dropdown", "List"}},
    };
    return defs;
}

struct ItemData { int enumIndex; int value; };

// The userdata at idx if its metatable is `meta`, else null (no error).
void* testUdata(lua_State* L, int idx, const char* meta)
{
    void* p = lua_touserdata(L, idx);
    if (!p || !lua_getmetatable(L, idx))
        return nullptr;
    luaL_getmetatable(L, meta);
    const bool same = lua_rawequal(L, -1, -2);
    lua_pop(L, 2);
    return same ? p : nullptr;
}

void pushEnum(lua_State* L, int enumIndex)
{
    *static_cast<int*>(lua_newuserdata(L, sizeof(int))) = enumIndex;
    luaL_getmetatable(L, EnumMeta);
    lua_setmetatable(L, -2);
}

const ItemData* toItem(lua_State* L, int idx)
{
    return static_cast<const ItemData*>(luaL_checkudata(L, idx, EnumItemMeta));
}

QString itemPath(const ItemData& d)
{
    const EnumDef& def = enumDefs()[size_t(d.enumIndex)];
    return QStringLiteral("Enum.%1.%2").arg(def.name, def.items[size_t(d.value)]);
}

// ---- Enum (the global) ----

int enumsGetEnums(lua_State* L)
{
    const auto& defs = enumDefs();
    lua_createtable(L, int(defs.size()), 0);
    for (size_t i = 0; i < defs.size(); ++i) {
        pushEnum(L, int(i));
        lua_rawseti(L, -2, int(i + 1));
    }
    return 1;
}

int enumsIndex(lua_State* L)
{
    const char* key = luaL_checkstring(L, 2);
    if (std::strcmp(key, "GetEnums") == 0) {
        lua_pushcfunction(L, enumsGetEnums, "GetEnums");
        return 1;
    }
    const auto& defs = enumDefs();
    for (size_t i = 0; i < defs.size(); ++i)
        if (std::strcmp(key, defs[i].name) == 0) {
            pushEnum(L, int(i));
            return 1;
        }
    luaL_error(L, "'%s' is not an enum (Enum has: %s)", key, qPrintable([&] {
        QStringList names;
        for (const EnumDef& d : defs) names << d.name;
        return names.join(", ");
    }()));
    return 0;
}

int readOnly(lua_State* L)
{
    luaL_error(L, "enums can't be changed");
    return 0;
}

// ---- Enum.XAlignment ----

int enumGetEnumItems(lua_State* L)
{
    const int e = *static_cast<int*>(luaL_checkudata(L, 1, EnumMeta));
    const EnumDef& def = enumDefs()[size_t(e)];
    lua_createtable(L, int(def.items.size()), 0);
    for (size_t i = 0; i < def.items.size(); ++i) {
        pushEnumItem(L, EnumId(e), int(i));
        lua_rawseti(L, -2, int(i + 1));
    }
    return 1;
}

int enumIndex(lua_State* L)
{
    const int e = *static_cast<int*>(luaL_checkudata(L, 1, EnumMeta));
    const char* key = luaL_checkstring(L, 2);
    if (std::strcmp(key, "GetEnumItems") == 0) {
        lua_pushcfunction(L, enumGetEnumItems, "GetEnumItems");
        return 1;
    }
    const EnumDef& def = enumDefs()[size_t(e)];
    for (size_t i = 0; i < def.items.size(); ++i)
        if (std::strcmp(key, def.items[i]) == 0) {
            pushEnumItem(L, EnumId(e), int(i));
            return 1;
        }
    QStringList names;
    for (const char* n : def.items) names << n;
    luaL_error(L, "'%s' is not a member of Enum.%s (it has: %s)", key, def.name, qPrintable(names.join(", ")));
    return 0;
}

int enumToString(lua_State* L)
{
    const int e = *static_cast<int*>(luaL_checkudata(L, 1, EnumMeta));
    pushString(L, QStringLiteral("Enum.%1").arg(enumDefs()[size_t(e)].name));
    return 1;
}

int enumEq(lua_State* L)
{
    lua_pushboolean(L, *static_cast<int*>(luaL_checkudata(L, 1, EnumMeta))
                           == *static_cast<int*>(luaL_checkudata(L, 2, EnumMeta)));
    return 1;
}

// ---- Enum.XAlignment.Left ----

int itemIndex(lua_State* L)
{
    const ItemData& d = *toItem(L, 1);
    const char* key = luaL_checkstring(L, 2);
    if (std::strcmp(key, "Name") == 0)          pushString(L, QString::fromLatin1(enumDefs()[size_t(d.enumIndex)].items[size_t(d.value)]));
    else if (std::strcmp(key, "Value") == 0)    lua_pushinteger(L, d.value);
    else if (std::strcmp(key, "EnumType") == 0) pushEnum(L, d.enumIndex);
    else luaL_error(L, "EnumItem has no member '%s' (it has Name, Value and EnumType)", key);
    return 1;
}

int itemToString(lua_State* L)
{
    pushString(L, itemPath(*toItem(L, 1)));
    return 1;
}

int itemEq(lua_State* L)
{
    const ItemData& a = *toItem(L, 1);
    const ItemData& b = *toItem(L, 2);
    lua_pushboolean(L, a.enumIndex == b.enumIndex && a.value == b.value);
    return 1;
}

void newMeta(lua_State* L, const char* name, const char* type, lua_CFunction index, lua_CFunction toString,
             lua_CFunction eq)
{
    luaL_newmetatable(L, name);
    lua_pushcfunction(L, index, "__index");
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, readOnly, "__newindex");
    lua_setfield(L, -2, "__newindex");
    if (toString) {
        lua_pushcfunction(L, toString, "__tostring");
        lua_setfield(L, -2, "__tostring");
    }
    if (eq) {
        lua_pushcfunction(L, eq, "__eq");
        lua_setfield(L, -2, "__eq");
    }
    lua_pushstring(L, type);
    lua_setfield(L, -2, "__type");
    lua_pop(L, 1);
}

int enumsToString(lua_State* L)
{
    lua_pushstring(L, "Enum");
    return 1;
}

} // namespace

void pushEnumItem(lua_State* L, EnumId e, int value)
{
    auto* d = static_cast<ItemData*>(lua_newuserdata(L, sizeof(ItemData)));
    d->enumIndex = int(e);
    d->value = value;
    luaL_getmetatable(L, EnumItemMeta);
    lua_setmetatable(L, -2);
}

int checkEnumItem(lua_State* L, int idx, EnumId e, const char* what)
{
    const EnumDef& def = enumDefs()[size_t(e)];
    QStringList names;
    for (const char* n : def.items) names << n;

    if (lua_type(L, idx) == LUA_TSTRING) {   // "Left" / "left" also work
        const QString s = toQString(L, idx).trimmed();
        for (int i = 0; i < names.size(); ++i)
            if (names[i].compare(s, Qt::CaseInsensitive) == 0)
                return i;
        luaL_error(L, "%s must be one of Enum.%s.%s (got \"%s\")", what, def.name,
                   qPrintable(names.join(QStringLiteral(", Enum.%1.").arg(def.name))), qPrintable(s));
    }
    if (const auto* d = static_cast<const ItemData*>(testUdata(L, idx, EnumItemMeta))) {
        if (d->enumIndex == int(e))
            return d->value;
        luaL_error(L, "%s must be an Enum.%s item, not %s", what, def.name, qPrintable(itemPath(*d)));
    }
    luaL_error(L, "%s must be an Enum.%s item, e.g. Enum.%s.%s (got a %s)", what, def.name, def.name,
               def.items[0], luaL_typename(L, idx));
    return 0;
}

void registerEnum(lua_State* L)
{
    newMeta(L, EnumsMeta, "Enums", enumsIndex, enumsToString, nullptr);
    newMeta(L, EnumMeta, "Enum", enumIndex, enumToString, enumEq);
    newMeta(L, EnumItemMeta, "EnumItem", itemIndex, itemToString, itemEq);

    lua_newuserdata(L, 1);
    luaL_getmetatable(L, EnumsMeta);
    lua_setmetatable(L, -2);
    lua_setglobal(L, "Enum");
}

} // namespace lumen::api
