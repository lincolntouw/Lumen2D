// fs library: reading and writing files in the project folder.
//
//   fs.writeFile("data/level1.txt", "hello")        -- strings or buffers
//   local text = fs.readFile("data/level1.txt")      -- -> string
//   local bytes = fs.readBuffer("maps/level1.bin")   -- -> buffer
//   for _, name in fs.readDir("data") do ... end
//
// Paths are relative to the project folder, like every other path in a game
// (images, sounds, scenes). Anything outside it - an absolute path, or ".."
// climbing out - is an error, so a script can only touch its own project.
// In an exported game that's the game/ folder next to the exe; it may be
// read-only there (Program Files), so for player progress use game.save.

#include "core/api/ApiCommon.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

#include <cstring>

namespace lumen::api {
namespace {

constexpr qint64 MaxReadBytes = 256LL * 1024 * 1024;

[[noreturn]] void fsError(lua_State* L, const char* fn, const QString& what)
{
    const QByteArray msg = what.toUtf8();
    luaL_error(L, "fs.%s: %s", fn, msg.constData());
    std::abort();   // not reached
}

// The absolute path for the project-relative path at idx; errors if it leaves
// the project folder.
QString checkPath(lua_State* L, int idx, const char* fn, bool allowRoot = false)
{
    const QString rel = checkQString(L, idx);
    const QString shown = rel.isEmpty() ? QStringLiteral("\"\"") : "'" + rel + "'";
    if (QDir::isAbsolutePath(rel) || rel.startsWith('/') || rel.startsWith('\\') || rel.contains(':'))
        fsError(L, fn, shown + " must be a path inside the project folder, like \"data/save.txt\"");
    const QString root = QDir::cleanPath(runtime(L)->projectRoot());
    const QString abs = QDir::cleanPath(root + '/' + rel);
    const bool inside = abs.startsWith(root + '/', Qt::CaseInsensitive);
    if (!inside && !(allowRoot && abs.compare(root, Qt::CaseInsensitive) == 0))
        fsError(L, fn, shown + " is outside the project folder");
    return abs;
}

QByteArray checkData(lua_State* L, int idx, const char* fn)
{
    if (lua_isbuffer(L, idx)) {
        size_t len = 0;
        const void* p = lua_tobuffer(L, idx, &len);
        return QByteArray(static_cast<const char*>(p), qsizetype(len));
    }
    if (lua_type(L, idx) == LUA_TSTRING) {
        size_t len = 0;
        const char* s = lua_tolstring(L, idx, &len);
        return QByteArray(s, qsizetype(len));
    }
    fsError(L, fn, QStringLiteral("the contents must be a string or a buffer (got %1)").arg(luaL_typename(L, idx)));
}

QByteArray readAll(lua_State* L, int idx, const char* fn)
{
    const QString path = checkPath(L, idx, fn);
    const QString rel = toQString(L, idx);
    QFile file(path);
    if (!QFileInfo(path).isFile())
        fsError(L, fn, "'" + rel + "' doesn't exist (or is a folder)");
    if (file.size() > MaxReadBytes)
        fsError(L, fn, "'" + rel + "' is too big to read (over 256 MB)");
    if (!file.open(QIODevice::ReadOnly))
        fsError(L, fn, "can't read '" + rel + "': " + file.errorString());
    return file.readAll();
}

// fs.readFile(path) -> string
int fsReadFile(lua_State* L)
{
    const QByteArray data = readAll(L, 1, "readFile");
    lua_pushlstring(L, data.constData(), size_t(data.size()));
    return 1;
}

// fs.readBuffer(path) -> buffer
int fsReadBuffer(lua_State* L)
{
    const QByteArray data = readAll(L, 1, "readBuffer");
    void* b = lua_newbuffer(L, size_t(data.size()));
    if (!data.isEmpty())
        std::memcpy(b, data.constData(), size_t(data.size()));
    return 1;
}

void makeParent(lua_State* L, const QString& path, const char* fn)
{
    const QString dir = QFileInfo(path).absolutePath();
    if (!QDir().mkpath(dir))
        fsError(L, fn, "can't make the folder " + QDir::toNativeSeparators(dir));
}

// fs.writeFile(path, contents): replaces the file (made with its folders if needed).
int fsWriteFile(lua_State* L)
{
    const QString path = checkPath(L, 1, "writeFile");
    const QByteArray data = checkData(L, 2, "writeFile");
    if (QFileInfo(path).isDir())
        fsError(L, "writeFile", "'" + toQString(L, 1) + "' is a folder");
    makeParent(L, path, "writeFile");
    QSaveFile file(path);   // all or nothing: never a half-written file
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
        fsError(L, "writeFile", "can't write '" + toQString(L, 1) + "': " + file.errorString());
    return 0;
}

// fs.appendFile(path, contents): adds to the end (makes the file if needed).
int fsAppendFile(lua_State* L)
{
    const QString path = checkPath(L, 1, "appendFile");
    const QByteArray data = checkData(L, 2, "appendFile");
    makeParent(L, path, "appendFile");
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Append) || file.write(data) != data.size())
        fsError(L, "appendFile", "can't write '" + toQString(L, 1) + "': " + file.errorString());
    return 0;
}

int fsExists(lua_State* L)
{
    lua_pushboolean(L, QFileInfo::exists(checkPath(L, 1, "exists", true)));
    return 1;
}

int fsIsFile(lua_State* L)
{
    lua_pushboolean(L, QFileInfo(checkPath(L, 1, "isFile")).isFile());
    return 1;
}

int fsIsDir(lua_State* L)
{
    lua_pushboolean(L, QFileInfo(checkPath(L, 1, "isDir", true)).isDir());
    return 1;
}

// fs.readDir(path = "") -> { name }: the files and folders in it, sorted.
int fsReadDir(lua_State* L)
{
    if (lua_isnoneornil(L, 1)) {
        lua_settop(L, 0);
        lua_pushstring(L, "");
    }
    const QString path = checkPath(L, 1, "readDir", true);
    const QDir dir(path);
    if (!dir.exists())
        fsError(L, "readDir", "'" + toQString(L, 1) + "' isn't a folder");
    const QStringList names = dir.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden,
                                            QDir::Name | QDir::IgnoreCase);
    lua_createtable(L, int(names.size()), 0);
    for (int i = 0; i < names.size(); ++i) {
        pushString(L, names[i]);
        lua_rawseti(L, -2, i + 1);
    }
    return 1;
}

// fs.makeDir(path): makes the folder and any missing parents.
int fsMakeDir(lua_State* L)
{
    const QString path = checkPath(L, 1, "makeDir");
    if (QFileInfo(path).isFile())
        fsError(L, "makeDir", "'" + toQString(L, 1) + "' is a file");
    if (!QDir().mkpath(path))
        fsError(L, "makeDir", "can't make '" + toQString(L, 1) + "'");
    return 0;
}

// fs.removeFile(path): deletes a file (nothing happens if it isn't there).
int fsRemoveFile(lua_State* L)
{
    const QString path = checkPath(L, 1, "removeFile");
    const QFileInfo info(path);
    if (info.isDir())
        fsError(L, "removeFile", "'" + toQString(L, 1) + "' is a folder (use fs.removeDir)");
    if (info.exists() && !QFile::remove(path))
        fsError(L, "removeFile", "can't delete '" + toQString(L, 1) + "'");
    return 0;
}

// fs.removeDir(path): deletes an empty folder. Never deletes a folder's
// contents: a typo can't wipe out the project.
int fsRemoveDir(lua_State* L)
{
    const QString path = checkPath(L, 1, "removeDir");
    const QFileInfo info(path);
    if (!info.exists())
        return 0;
    if (!info.isDir())
        fsError(L, "removeDir", "'" + toQString(L, 1) + "' is a file (use fs.removeFile)");
    if (!QDir(path).isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden))
        fsError(L, "removeDir", "'" + toQString(L, 1) + "' isn't empty (delete what's in it first)");
    if (!QDir().rmdir(path))
        fsError(L, "removeDir", "can't delete '" + toQString(L, 1) + "'");
    return 0;
}

} // namespace

void registerFs(lua_State* L)
{
    static const luaL_Reg lib[] = {
        {"readFile", fsReadFile},
        {"readBuffer", fsReadBuffer},
        {"writeFile", fsWriteFile},
        {"appendFile", fsAppendFile},
        {"exists", fsExists},
        {"isFile", fsIsFile},
        {"isDir", fsIsDir},
        {"readDir", fsReadDir},
        {"makeDir", fsMakeDir},
        {"removeFile", fsRemoveFile},
        {"removeDir", fsRemoveDir},
        {nullptr, nullptr},
    };
    luaL_register(L, "fs", lib);
    lua_pop(L, 1);
}

} // namespace lumen::api
