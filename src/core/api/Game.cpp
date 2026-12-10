// game library: the frame loop, time, screen size and save data.

#include "core/api/ApiCommon.h"

#include "core/GameSession.h"
#include "core/LogBus.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

#include <cmath>
#include <cstdlib>

namespace lumen::api {
namespace {

// ---- save data: game.save / game.load ----
//
// One JSON file per game, named after the project:
//   <user data folder>/Lumen2D/saves/<project name>.json
//   (Windows: %LOCALAPPDATA%\Lumen2D\saves\)
// The editor and the exported game share it. Values are converted to JSON:
// nil, booleans, numbers, strings, Colors ({"$color": "#ff8800"}), lists and
// tables with string keys, nested. Anything else is an error.

constexpr int SaveMaxDepth = 64;

QString saveFilePath(lua_State* L)
{
    QString name = runtime(L)->session()->project().name.trimmed();
    name.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9 _.-]")), QStringLiteral("_"));
    if (name.isEmpty() || name.startsWith('.'))
        name.prepend("game");
    const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    return QDir(base).filePath(QStringLiteral("Lumen2D/saves/%1.json").arg(name));
}

// The save file's contents, read again only when the file changes on disk.
struct SaveCache
{
    QJsonObject data;
    QDateTime modified;
    bool loaded = false;
};

QJsonObject& saveData(const QString& path)
{
    static QHash<QString, SaveCache> cache;
    SaveCache& c = cache[path];
    const QFileInfo info(path);
    const QDateTime modified = info.exists() ? info.lastModified() : QDateTime();
    if (c.loaded && modified == c.modified)
        return c.data;

    c = SaveCache{};
    c.loaded = true;
    c.modified = modified;
    QFile file(path);
    if (info.exists() && file.open(QIODevice::ReadOnly)) {
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &err);
        if (doc.isObject()) {
            c.data = doc.object();
        } else {
            // Keep a copy: the next game.save overwrites the file.
            file.close();
            const QString backup = path + QStringLiteral(".damaged");
            QFile::remove(backup);
            QFile::copy(path, backup);
            log().warning(QStringLiteral("Save file %1 is damaged (%2); starting with empty save data. "
                                         "A copy was kept as %3")
                              .arg(QDir::toNativeSeparators(path), err.errorString(),
                                   QFileInfo(backup).fileName()));
        }
    }
    return c.data;
}

QString describeType(lua_State* L, int idx)
{
    if (luaL_getmetafield(L, idx, "__type")) {   // Entity, Joint, Window, ...
        const QString t = toQString(L, -1);
        lua_pop(L, 1);
        if (!t.isEmpty())
            return t;
    }
    return QString::fromUtf8(luaL_typename(L, idx));
}

[[noreturn]] void saveError(lua_State* L, const QString& where, const QString& what)
{
    const QByteArray msg = QStringLiteral("game.save: %1 (at %2)").arg(what, where).toUtf8();
    luaL_error(L, "%s", msg.constData());
    std::abort();   // not reached: luaL_error does not return
}

QJsonValue toJson(lua_State* L, int idx, const QString& where, QList<const void*>& path)
{
    switch (lua_type(L, idx)) {
    case LUA_TNIL:
        return QJsonValue::Null;
    case LUA_TBOOLEAN:
        return bool(lua_toboolean(L, idx));
    case LUA_TNUMBER: {
        const double v = lua_tonumber(L, idx);
        if (!std::isfinite(v))
            saveError(L, where, QStringLiteral("can't save nan or inf"));
        return v;
    }
    case LUA_TSTRING:
        return toQString(L, idx);
    case LUA_TUSERDATA:
        if (isColor(L, idx))
        {
            const QColor c = checkColor(L, idx);
            return QJsonObject{{QStringLiteral("$color"), c.name(c.alpha() == 255 ? QColor::HexRgb : QColor::HexArgb)}};
        }
        break;
    case LUA_TTABLE: {
        const void* self = lua_topointer(L, idx);
        if (path.contains(self))
            saveError(L, where, QStringLiteral("a table can't contain itself"));
        if (path.size() >= SaveMaxDepth)
            saveError(L, where, QStringLiteral("tables nested too deep"));
        luaL_checkstack(L, 4, "game.save: tables nested too deep");
        path.append(self);

        // A list (keys exactly 1..n) becomes a JSON array, anything else an object.
        const int n = lua_objlen(L, idx);
        int count = 0;
        lua_pushnil(L);
        while (lua_next(L, idx) != 0) {
            ++count;
            lua_pop(L, 1);
        }

        QJsonValue result;
        if (count == n) {
            QJsonArray array;
            for (int i = 1; i <= n; ++i) {
                lua_rawgeti(L, idx, i);
                array.append(toJson(L, lua_gettop(L), QStringLiteral("%1[%2]").arg(where).arg(i), path));
                lua_pop(L, 1);
            }
            result = array;
        } else {
            QJsonObject object;
            lua_pushnil(L);
            while (lua_next(L, idx) != 0) {
                if (lua_type(L, -2) != LUA_TSTRING)
                    saveError(L, where, QStringLiteral("keys must be strings, or the table must be a list (1, 2, 3, ...)"));
                const QString key = toQString(L, -2);
                if (key == QLatin1String("$color"))
                    saveError(L, where, QStringLiteral("the key \"$color\" is reserved"));
                object.insert(key, toJson(L, lua_gettop(L), where + '.' + key, path));
                lua_pop(L, 1);
            }
            result = object;
        }
        path.removeLast();
        return result;
    }
    default:
        break;
    }
    const QString type = describeType(L, idx);
    const bool vowel = QStringLiteral("AEIOUaeiou").contains(type.left(1));
    saveError(L, where, QStringLiteral("can't save %1 %2 (only nil, booleans, numbers, strings, Colors and tables)")
                            .arg(vowel ? "an" : "a", type));
}

void pushJson(lua_State* L, const QJsonValue& v)
{
    luaL_checkstack(L, 4, "game.load: save data nested too deep");
    switch (v.type()) {
    case QJsonValue::Bool:
        lua_pushboolean(L, v.toBool());
        break;
    case QJsonValue::Double:
        lua_pushnumber(L, v.toDouble());
        break;
    case QJsonValue::String:
        pushString(L, v.toString());
        break;
    case QJsonValue::Array: {
        const QJsonArray array = v.toArray();
        lua_createtable(L, int(array.size()), 0);
        for (qsizetype i = 0; i < array.size(); ++i) {
            pushJson(L, array.at(i));
            lua_rawseti(L, -2, int(i + 1));
        }
        break;
    }
    case QJsonValue::Object: {
        const QJsonObject object = v.toObject();
        const QJsonValue color = object.value(QStringLiteral("$color"));
        if (object.size() == 1 && color.isString() && QColor(color.toString()).isValid()) {
            pushColor(L, QColor(color.toString()));
            break;
        }
        lua_createtable(L, 0, int(object.size()));
        for (auto it = object.begin(); it != object.end(); ++it) {
            pushString(L, it.key());
            pushJson(L, it.value());
            lua_rawset(L, -3);
        }
        break;
    }
    default:   // Null, Undefined
        lua_pushnil(L);
        break;
    }
}

// game.save(key, value): stores value under key and writes the save file.
// game.save(key, nil) removes the key.
int gameSave(lua_State* L)
{
    const QString key = checkQString(L, 1);
    lua_settop(L, 2);
    QList<const void*> path;
    const QJsonValue value = toJson(L, 2, key, path);

    const QString file = saveFilePath(L);
    QJsonObject& data = saveData(file);
    if (value.isNull())
        data.remove(key);
    else
        data.insert(key, value);

    QDir().mkpath(QFileInfo(file).absolutePath());
    QSaveFile out(file);
    const bool ok = out.open(QIODevice::WriteOnly)
                    && out.write(QJsonDocument(data).toJson(QJsonDocument::Indented)) >= 0
                    && out.commit();
    if (!ok) {
        const QByteArray msg = QStringLiteral("game.save: couldn't write %1 (%2)")
                                   .arg(QDir::toNativeSeparators(file), out.errorString()).toUtf8();
        luaL_error(L, "%s", msg.constData());
    }
    return 0;
}

// game.load(key, default?): the value saved under key, or default (nil) if none.
int gameLoad(lua_State* L)
{
    const QString key = checkQString(L, 1);
    const QJsonObject& data = saveData(saveFilePath(L));
    const auto it = data.constFind(key);
    if (it == data.constEnd() || it->isNull()) {
        lua_settop(L, 2);   // default, or nil
        return 1;
    }
    pushJson(L, *it);
    return 1;
}

// ---- frame loop, time, screen ----

// game.onUpdate(fn) -> Connection: the older way to write game.updated:connect(fn).
int gameOnUpdate(lua_State* L)
{
    luaL_checktype(L, 1, LUA_TFUNCTION);
    return connectSignal(L, runtime(L)->signalFor(SignalOwner::Game, 0, SignalEvent::Updated), 1);
}

int gameTime(lua_State* L)
{
    lua_pushnumber(L, runtime(L)->session()->elapsed());
    return 1;
}

// game.setFrameRate(fps?): frames per second to aim for; nil or 0 = the
// monitor's refresh rate. Physics stays at 60 Hz.
int gameSetFrameRate(lua_State* L)
{
    int fps = 0;
    if (!lua_isnoneornil(L, 1)) {
        const double v = luaL_checknumber(L, 1);
        if (v != 0 && !(v >= 10 && v <= 1000))
            luaL_error(L, "setFrameRate: from 10 to 1000 frames per second, or 0 / nil for the monitor's rate (got %f)", v);
        fps = int(std::lround(v));
    }
    runtime(L)->session()->setFrameRate(fps);
    return 0;
}

// game.getFrameRate() -> the frame rate it aims for (the monitor's, if set to that).
int gameGetFrameRate(lua_State* L)
{
    lua_pushnumber(L, runtime(L)->session()->targetFrameRate());
    return 1;
}

// game.fps() -> frames per second actually reached (smoothed).
int gameFps(lua_State* L)
{
    lua_pushnumber(L, runtime(L)->session()->fps());
    return 1;
}

int gameScreenSize(lua_State* L)
{
    const QSize s = runtime(L)->session()->viewportSize();
    lua_pushnumber(L, s.width());
    lua_pushnumber(L, s.height());
    return 2;
}

} // namespace

void registerGame(lua_State* L)
{
    static const luaL_Reg lib[] = {
        {"onUpdate", gameOnUpdate},
        {"time", gameTime},
        {"screenSize", gameScreenSize},
        {"setFrameRate", gameSetFrameRate},
        {"getFrameRate", gameGetFrameRate},
        {"fps", gameFps},
        {"save", gameSave},
        {"load", gameLoad},
        {nullptr, nullptr},
    };
    luaL_register(L, "game", lib);
    // game.updated: fires every frame with dt (LuauRuntime::update).
    pushSignal(L, runtime(L)->signalFor(SignalOwner::Game, 0, SignalEvent::Updated));
    lua_setfield(L, -2, "updated");
    lua_pop(L, 1);
}

} // namespace lumen::api