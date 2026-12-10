#pragma once
// Shared helpers for the script API bindings in this folder.
//
// One file per library:   Globals.cpp (print, warn, require)   Entity.cpp
//                         World.cpp   Input.cpp   Game.cpp      Camera.cpp
//                         Task.cpp    Color.cpp     Window.cpp
//                         Signal.cpp (Signal, Connection)   Sound.cpp   Fs.cpp
// Each file ends with a register*() function, called from LuauRuntime's
// constructor. To add a library: write Foo.cpp with registerFoo(L), declare it
// below, call it in LuauRuntime.cpp, add it to src/core/CMakeLists.txt, then
// document it in src/editor/resources/api/lumen.d.luau and docs/SCRIPTING_API.md.

#include "core/Particles.h"
#include "core/GameWorld.h"
#include "core/LuauRuntime.h"

#include <lua.h>
#include <lualib.h>

#include <QByteArray>
#include <QColor>
#include <QString>
#include <vector>

namespace lumen::api {

constexpr const char* EntityMeta = "Lumen.Entity";
constexpr const char* ColorMeta = "Lumen.Color";
constexpr const char* ModulesKey = "Lumen.Modules";   // registry table: require() cache

// ---- access to the engine from a binding ----
LuauRuntime* runtime(lua_State* L);
GameWorld& world(lua_State* L);

// ---- strings ----
void pushString(lua_State* L, const QString& s);
QString toQString(lua_State* L, int idx);
QString checkQString(lua_State* L, int idx);
QString joinArgs(lua_State* L);   // all arguments, tab-separated (like print)
// Readable text for any value: tables print as {x = 1, y = 2} (sorted keys,
// nested and long tables indented), everything else as tostring() would.
QString formatValue(lua_State* L, int idx);

// Reads an optional number field from the table at `idx` (which may be nil).
double optField(lua_State* L, int idx, const char* key, double fallback);

// Compiles source and pushes the resulting function, or an error message.
bool loadChunk(lua_State* L, const QString& chunkName, QByteArray source);

// ---- Entity (Entity.cpp) ----
void pushEntity(lua_State* L, int id);
void pushEntityList(lua_State* L, const std::vector<const Entity*>& list);   // {Entity}
int checkEntityId(lua_State* L, int idx);
Entity& checkLiveEntity(lua_State* L, int idx);
void setEntityField(lua_State* L, Entity& e, const char* key, int valueIdx);

// ---- Color (Color.cpp) ----
void pushColor(lua_State* L, const QColor& c);
// A Color value or a colour string ("#ff8800", "red") at `idx`; errors otherwise.
QColor checkColor(lua_State* L, int idx);
// True if the value at `idx` is a Color (no error otherwise).
bool isColor(lua_State* L, int idx);

// ---- Enum (Enum.cpp) ----
enum class EnumId { XAlignment, YAlignment, Shape, Widget };   // same order as enumDefs() in Enum.cpp
void pushEnumItem(lua_State* L, EnumId e, int value);
// The value of an Enum item of `e` at `idx` (its name as a string works too,
// any case). Errors otherwise, naming the property `what`.
int checkEnumItem(lua_State* L, int idx, EnumId e, const char* what);

// ---- particles (World.cpp): world.burst / entity:burst ----
// Reads a burst options table at `idx` (may be nil). `at` is the default
// position (x / y in the table win); `screenSpace` the default for that.
BurstOptions checkBurstOptions(lua_State* L, int idx, QPointF at, bool screenSpace);

// ---- Signal / Connection (Signal.cpp) ----
void pushSignal(lua_State* L, int signal);
// Connects the function at fnIdx to `signal` and pushes the Connection (returns 1).
int connectSignal(lua_State* L, int signal, int fnIdx, bool once = false);

// ---- key and mouse button names (Input.cpp) ----
QString keyName(int qtKey);               // Qt::Key_Space -> "Space"
QString mouseButtonName(int qtButton);    // Qt::LeftButton -> "Left"

// ---- bindings shared by two libraries (World.cpp, used by Camera.cpp) ----
int worldSetCamera(lua_State* L);
int worldGetCamera(lua_State* L);
int worldSetZoom(lua_State* L);

// ---- registration, one per file ----
void registerGlobals(lua_State* L);
void registerEntity(lua_State* L);
void registerWorld(lua_State* L);
void registerInput(lua_State* L);
void registerGame(lua_State* L);
void registerCamera(lua_State* L);
void registerTask(lua_State* L);
void registerColor(lua_State* L);
void registerWindow(lua_State* L);   // after registerGame (adds game.window)
void registerJoint(lua_State* L);
void registerRandom(lua_State* L);
void pushJointHandle(lua_State* L, int handle);   // a Joint value (Joint.cpp)
void registerWidget(lua_State* L);
int windowAddWidget(lua_State* L, int windowId);   // window:add (Widget.cpp); args at 2, 3
void registerEnum(lua_State* L);
void registerSignal(lua_State* L);   // before the libraries that have signals
void registerSound(lua_State* L);
void registerFs(lua_State* L);

} // namespace lumen::api
