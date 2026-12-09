#include "core/api/ApiCommon.h"

#include "core/GameSession.h"

#include <luacode.h>

#include <QStringList>

#include <algorithm>
#include <cstdlib>
#include <vector>

namespace lumen::api {

LuauRuntime* runtime(lua_State* L)
{
    return static_cast<LuauRuntime*>(lua_callbacks(L)->userdata);
}

GameWorld& world(lua_State* L)
{
    return runtime(L)->session()->world();
}

void pushString(lua_State* L, const QString& s)
{
    const QByteArray utf8 = s.toUtf8();
    lua_pushlstring(L, utf8.constData(), size_t(utf8.size()));
}

QString toQString(lua_State* L, int idx)
{
    size_t len = 0;
    const char* s = lua_tolstring(L, idx, &len);
    return s ? QString::fromUtf8(s, qsizetype(len)) : QString();
}

QString checkQString(lua_State* L, int idx)
{
    size_t len = 0;
    const char* s = luaL_checklstring(L, idx, &len);
    return QString::fromUtf8(s, qsizetype(len));
}

// ---- formatValue: readable text for print/warn ----
namespace {

constexpr int FormatMaxDepth = 4;     // deeper tables print as {...}
constexpr int FormatMaxItems = 50;    // more entries print as "... (N more)"
constexpr int FormatInlineWidth = 72; // longer tables are split over several lines

QString plainToString(lua_State* L, int idx)
{
    size_t len = 0;
    const char* s = luaL_tolstring(L, idx, &len);   // honours __tostring
    QString out = QString::fromUtf8(s, qsizetype(len));
    lua_pop(L, 1);
    return out;
}

QString quoted(const QString& s)
{
    QString out = s;
    out.replace('\\', "\\\\").replace('"', "\\\"").replace('\n', "\\n").replace('\r', "\\r").replace('\t', "\\t");
    return '"' + out + '"';
}

bool isIdentifier(const QString& s)
{
    static const QStringList keywords = {
        "and", "break", "do", "else", "elseif", "end", "false", "for", "function", "if", "in",
        "local", "nil", "not", "or", "repeat", "return", "then", "true", "until", "while"};
    if (s.isEmpty() || s[0].isDigit() || keywords.contains(s))
        return false;
    for (const QChar c : s)
        if (!(c.isLetterOrNumber() || c == '_') || c.unicode() > 127)
            return false;
    return true;
}

QString formatAt(lua_State* L, int idx, int depth, QList<const void*>& path);

// One table entry: how it sorts and how it prints.
struct FormatEntry
{
    int group;          // 0 = number keys, 1 = string keys, 2 = other keys
    double number;
    QString key;        // sort key for strings / others
    QString text;       // "key = value" or just "value" for list items
};

QString formatTable(lua_State* L, int idx, int depth, QList<const void*>& path)
{
    const void* self = lua_topointer(L, idx);
    if (path.contains(self))
        return "<cycle>";
    if (depth >= FormatMaxDepth)
        return "{...}";
    luaL_checkstack(L, 6, "print: table too deep");
    path.append(self);

    QStringList items;
    int total = 0;
    int listItems = 0;   // the first `listItems` of `items` have no key

    // The list part (1..n) keeps its order and prints without keys.
    const int n = lua_objlen(L, idx);
    for (int i = 1; i <= n; ++i) {
        ++total;
        if (items.size() < FormatMaxItems) {
            lua_rawgeti(L, idx, i);
            items << formatAt(L, lua_gettop(L), depth + 1, path);
            lua_pop(L, 1);
        }
    }
    listItems = int(items.size());

    // Everything else, sorted (numbers, then names) so output is stable.
    std::vector<FormatEntry> entries;
    lua_pushnil(L);
    while (lua_next(L, idx) != 0) {
        const int keyIdx = lua_gettop(L) - 1;
        const int type = lua_type(L, keyIdx);
        if (type == LUA_TNUMBER) {
            const double k = lua_tonumber(L, keyIdx);
            if (k >= 1 && k <= n && k == double(int(k))) {
                lua_pop(L, 1);
                continue;   // already printed as a list item
            }
        }
        ++total;
        if (entries.size() < size_t(FormatMaxItems * 4)) {
            FormatEntry e{2, 0.0, {}, {}};
            QString keyText;
            if (type == LUA_TNUMBER) {
                e.group = 0;
                e.number = lua_tonumber(L, keyIdx);
                keyText = '[' + plainToString(L, keyIdx) + ']';
            } else if (type == LUA_TSTRING) {
                e.group = 1;
                e.key = toQString(L, keyIdx);   // safe: the key is already a string
                keyText = isIdentifier(e.key) ? e.key : '[' + quoted(e.key) + ']';
            } else {
                e.key = plainToString(L, keyIdx);
                keyText = '[' + e.key + ']';
            }
            e.text = keyText + " = " + formatAt(L, lua_gettop(L), depth + 1, path);
            entries.push_back(std::move(e));
        }
        lua_pop(L, 1);   // value; the key stays for lua_next
    }
    std::sort(entries.begin(), entries.end(), [](const FormatEntry& a, const FormatEntry& b) {
        if (a.group != b.group)
            return a.group < b.group;
        return a.group == 0 ? a.number < b.number : a.key < b.key;
    });
    for (const FormatEntry& e : entries) {
        if (items.size() >= FormatMaxItems)
            break;
        items << e.text;
    }
    if (total > items.size())
        items << QStringLiteral("... (%1 more)").arg(total - items.size());

    path.removeLast();
    if (items.isEmpty())
        return "{}";

    // One line if it fits, otherwise one entry per line, indented.
    const QString oneLine = "{" + items.join(", ") + "}";
    const int indent = depth * 2;
    if (indent + oneLine.size() <= FormatInlineWidth && !oneLine.contains('\n'))
        return oneLine;
    // Short list items share lines; keyed entries get one line each.
    const QString pad(indent + 2, ' ');
    QString out = "{\n";
    QString line;
    auto flush = [&] {
        if (!line.isEmpty())
            out += pad + line + "\n";
        line.clear();
    };
    for (int i = 0; i < items.size(); ++i) {
        const QString item = items[i] + ',';
        const bool packable = i < listItems && !item.contains('\n');
        if (!packable) {
            flush();
            out += pad + item + "\n";
        } else if (!line.isEmpty() && pad.size() + line.size() + 1 + item.size() > FormatInlineWidth) {
            flush();
            line = item;
        } else {
            line += (line.isEmpty() ? "" : " ") + item;
        }
    }
    flush();
    return out + QString(indent, ' ') + "}";
}

QString formatAt(lua_State* L, int idx, int depth, QList<const void*>& path)
{
    switch (lua_type(L, idx)) {
    case LUA_TSTRING:
        return quoted(toQString(L, idx));
    case LUA_TTABLE:
        if (luaL_getmetafield(L, idx, "__tostring")) {
            lua_pop(L, 1);
            return plainToString(L, idx);
        }
        return formatTable(L, idx, depth, path);
    default:
        return plainToString(L, idx);
    }
}

} // namespace

QString formatValue(lua_State* L, int idx)
{
    idx = lua_absindex(L, idx);
    if (lua_type(L, idx) == LUA_TSTRING)
        return toQString(L, idx);   // top-level strings print as they are
    QList<const void*> path;
    return formatAt(L, idx, 0, path);
}

QString joinArgs(lua_State* L)
{
    QStringList parts;
    const int n = lua_gettop(L);
    for (int i = 1; i <= n; ++i)
        parts << formatValue(L, i);
    return parts.join('\t');
}

double optField(lua_State* L, int idx, const char* key, double fallback)
{
    if (lua_isnoneornil(L, idx))
        return fallback;
    lua_getfield(L, idx, key);
    const double v = lua_isnil(L, -1) ? fallback : luaL_checknumber(L, -1);
    lua_pop(L, 1);
    return v;
}

bool loadChunk(lua_State* L, const QString& chunkName, QByteArray source)
{
    if (source.startsWith("\xEF\xBB\xBF"))   // UTF-8 BOM (Notepad adds one)
        source.remove(0, 3);

    lua_CompileOptions options = {};
    options.optimizationLevel = 1;
    options.debugLevel = 1;   // keep line numbers for error messages
    // Luau normally reads global paths like `game.window.title` once, when the
    // script loads ("imports"). game.window's fields change while the game
    // runs, so paths under `game` must be read every time.
    static const char* mutableGlobals[] = {"game", nullptr};
    options.mutableGlobals = mutableGlobals;

    size_t bytecodeSize = 0;
    char* bytecode = luau_compile(source.constData(), size_t(source.size()), &options, &bytecodeSize);
    const QByteArray chunk = ("=" + chunkName).toUtf8();   // '=' => use name as-is in errors
    const int status = luau_load(L, chunk.constData(), bytecode, bytecodeSize, 0);
    std::free(bytecode);
    return status == 0;
}

} // namespace lumen::api
