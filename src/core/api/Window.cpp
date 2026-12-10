// Window type: game.window (the game's own window) and Window.new() for extra,
// empty windows. A Luau Window value is just an id into GameSession's window
// list, like Entity.
//
// Inside the editor the game runs in the Viewport tab, so game.window isn't a
// real window there: its settings are remembered (and read back) but only take
// effect in the exported game. Window.new() makes real windows everywhere;
// they close when the game stops.

#include "core/api/ApiCommon.h"

#include "core/GameSession.h"
#include "core/LogBus.h"

#include <QGuiApplication>
#include <QScreen>
#include <QWidget>

#include <cstring>

namespace lumen::api {
namespace {

constexpr const char* WindowMeta = "Lumen.Window";

GameSession* session(lua_State* L) { return runtime(L)->session(); }

void pushWindow(lua_State* L, int id)
{
    int* data = static_cast<int*>(lua_newuserdata(L, sizeof(int)));
    *data = id;
    luaL_getmetatable(L, WindowMeta);
    lua_setmetatable(L, -2);
}

int checkWindowId(lua_State* L, int idx)
{
    return *static_cast<int*>(luaL_checkudata(L, idx, WindowMeta));
}

GameWindowState& checkWindow(lua_State* L, int idx)
{
    GameWindowState* w = session(L)->window(checkWindowId(L, idx));
    if (!w)
        luaL_error(L, "this window belongs to a game that has stopped");
    return *w;
}

// An open window, for changing it.
GameWindowState& checkOpenWindow(lua_State* L, int idx)
{
    GameWindowState& w = checkWindow(L, idx);
    if (!w.open)
        luaL_error(L, "the window has been closed");
    return w;
}

bool isMain(lua_State* L, int idx) { return checkWindowId(L, idx) == GameSession::MainWindowId; }

// The editor's stand-in for game.window: say once that changes apply later.
void noteVirtual(lua_State* L, const GameWindowState& w)
{
    static bool told = false;   // once per editor run is enough
    if (!w.widget && !told && !session(L)->hasHostWindow()) {
        told = true;
        log().system("game.window: window changes take effect in the exported game "
                     "(in Studio the game runs in the Viewport tab)");
    }
}

void applyResizable(QWidget* widget, bool resizable)
{
    if (resizable) {
        widget->setMinimumSize(0, 0);
        widget->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
    } else {
        widget->setFixedSize(widget->size());
    }
}

void setWindowField(lua_State* L, int windowIdx, GameWindowState& w, const char* key, int v)
{
    auto is = [key](const char* k) { return std::strcmp(key, k) == 0; };
    QWidget* widget = w.widget;
    const bool main = isMain(L, windowIdx);
    noteVirtual(L, w);

    if (is("title")) {
        w.title = checkQString(L, v);
        if (widget) widget->setWindowTitle(w.title);
    } else if (is("width") || is("height")) {
        const int value = std::max(1, int(luaL_checknumber(L, v)));
        QSize size = widget ? widget->size() : w.size;
        is("width") ? size.setWidth(value) : size.setHeight(value);
        w.size = size;
        if (widget) {
            widget->resize(size);
            if (!w.resizable) widget->setFixedSize(size);
        }
    } else if (is("x") || is("y")) {
        const int value = int(luaL_checknumber(L, v));
        QPoint pos = widget ? widget->pos() : w.position;
        is("x") ? pos.setX(value) : pos.setY(value);
        w.position = pos;
        if (widget) widget->move(pos);
    } else if (is("resizable")) {
        w.resizable = luaL_checkboolean(L, v);
        if (widget) applyResizable(widget, w.resizable);
    } else if (is("visible")) {
        w.visible = luaL_checkboolean(L, v);
        if (widget) widget->setVisible(w.visible);
    } else if (is("antialiasing")) {
        // Drawing, so only game.window has it (the world is drawn there).
        if (!isMain(L, 1))
            luaL_error(L, "antialiasing is a game.window property (it's how the world is drawn)");
        world(L).antialiasing = luaL_checkboolean(L, v);
    } else if (is("alwaysOnTop")) {
        w.alwaysOnTop = luaL_checkboolean(L, v);
        if (widget) {
            const bool shown = widget->isVisible();
            widget->setWindowFlag(Qt::WindowStaysOnTopHint, w.alwaysOnTop);   // hides the window
            if (shown) widget->show();
        }
    } else if (is("fullscreen")) {
        w.fullscreen = luaL_checkboolean(L, v);
        if (widget && widget->isVisible())
            w.fullscreen ? widget->showFullScreen() : widget->showNormal();
    } else if (is("opacity")) {
        w.opacity = std::clamp(luaL_checknumber(L, v), 0.05, 1.0);
        if (widget) widget->setWindowOpacity(w.opacity);
    } else if (is("background")) {
        w.background = checkColor(L, v);
        if (main) {
            world(L).background = w.background;   // the game's window shows the world
        } else if (widget) {
            QPalette pal = widget->palette();
            pal.setColor(QPalette::Window, w.background);
            widget->setPalette(pal);
        }
    } else if (is("isOpen") || is("isMain")) {
        luaL_error(L, "Window.%s is read-only", key);
    } else {
        luaL_error(L, "Window has no property '%s'", key);
    }
}

// ------------------------------------------------------------ methods

int windowShow(lua_State* L)
{
    GameWindowState& w = checkOpenWindow(L, 1);
    w.visible = true;
    if (w.widget) w.fullscreen ? w.widget->showFullScreen() : w.widget->show();
    return 0;
}

int windowHide(lua_State* L)
{
    GameWindowState& w = checkOpenWindow(L, 1);
    w.visible = false;
    if (w.widget) w.widget->hide();
    return 0;
}

int windowClose(lua_State* L)
{
    GameWindowState& w = checkWindow(L, 1);
    if (!w.open)
        return 0;
    if (isMain(L, 1)) {
        session(L)->requestQuit();   // closes the game (stops Play in Studio)
        return 0;
    }
    // Deferred so the close handlers don't run inside this call.
    if (QWidget* widget = w.widget)
        QMetaObject::invokeMethod(widget, [widget] { widget->close(); }, Qt::QueuedConnection);
    return 0;
}

int windowCenter(lua_State* L)
{
    GameWindowState& w = checkOpenWindow(L, 1);
    QWidget* widget = w.widget;
    QScreen* screen = widget ? widget->screen() : QGuiApplication::primaryScreen();
    if (!screen)
        return 0;
    const QRect area = screen->availableGeometry();
    const QSize size = widget ? widget->frameGeometry().size() : w.size;
    w.position = area.center() - QPoint(size.width() / 2, size.height() / 2);
    if (widget) widget->move(w.position);
    return 0;
}

int windowFocus(lua_State* L)
{
    GameWindowState& w = checkOpenWindow(L, 1);
    if (w.widget) {
        w.widget->raise();
        w.widget->activateWindow();
    }
    return 0;
}

// window.closed / window.resized (fired by LuauRuntime::windowEvent).
int windowSignal(lua_State* L, int idx, SignalEvent event)
{
    checkWindow(L, idx);
    return runtime(L)->signalFor(SignalOwner::Window, checkWindowId(L, idx), event);
}

// The older window:onClose(fn) / onResize(fn) style -> Connection.
int windowOnClose(lua_State* L) { return connectSignal(L, windowSignal(L, 1, SignalEvent::Closed), 2); }
int windowOnResize(lua_State* L) { return connectSignal(L, windowSignal(L, 1, SignalEvent::Resized), 2); }

// window:add(kind, props?) -> Widget (api/Widget.cpp)
int windowAdd(lua_State* L)
{
    checkOpenWindow(L, 1);
    return windowAddWidget(L, checkWindowId(L, 1));
}

// ------------------------------------------------------------ metamethods

int windowIndex(lua_State* L)
{
    const char* key = luaL_checkstring(L, 2);
    auto is = [key](const char* k) { return std::strcmp(key, k) == 0; };

    static const luaL_Reg methods[] = {
        {"show", windowShow}, {"hide", windowHide}, {"close", windowClose}, {"center", windowCenter},
        {"focus", windowFocus}, {"onClose", windowOnClose}, {"onResize", windowOnResize}, {"add", windowAdd},
        {nullptr, nullptr},
    };
    for (const luaL_Reg* m = methods; m->name; ++m)
        if (is(m->name)) {
            lua_pushcfunction(L, m->func, m->name);
            return 1;
        }

    if (is("closed"))  { pushSignal(L, windowSignal(L, 1, SignalEvent::Closed)); return 1; }
    if (is("resized")) { pushSignal(L, windowSignal(L, 1, SignalEvent::Resized)); return 1; }

    const GameWindowState& w = checkWindow(L, 1);
    const QWidget* widget = w.widget;
    const bool main = isMain(L, 1);
    if (is("isOpen"))           lua_pushboolean(L, w.open);
    else if (is("isMain"))      lua_pushboolean(L, main);
    else if (is("title"))       pushString(L, widget ? widget->windowTitle() : w.title);
    else if (is("width") || is("height")) {
        // In the editor, game.window's size is the Viewport the game runs in.
        QSize size = widget ? widget->size() : (main ? session(L)->viewportSize() : w.size);
        lua_pushnumber(L, is("width") ? size.width() : size.height());
    }
    else if (is("x"))           lua_pushnumber(L, widget ? widget->x() : w.position.x());
    else if (is("y"))           lua_pushnumber(L, widget ? widget->y() : w.position.y());
    else if (is("resizable"))   lua_pushboolean(L, w.resizable);
    else if (is("visible"))     lua_pushboolean(L, widget ? widget->isVisible() : w.visible);
    else if (is("alwaysOnTop")) lua_pushboolean(L, w.alwaysOnTop);
    else if (is("antialiasing") && main) lua_pushboolean(L, world(L).antialiasing);
    else if (is("fullscreen"))  lua_pushboolean(L, widget ? widget->isFullScreen() : w.fullscreen);
    else if (is("opacity"))     lua_pushnumber(L, w.opacity);
    else if (is("background"))  pushColor(L, main ? world(L).background : w.background);
    else                        luaL_error(L, "Window has no property '%s'", key);
    return 1;
}

int windowNewIndex(lua_State* L)
{
    GameWindowState& w = checkOpenWindow(L, 1);
    setWindowField(L, 1, w, luaL_checkstring(L, 2), 3);
    return 0;
}

int windowToString(lua_State* L)
{
    GameWindowState* w = session(L)->window(checkWindowId(L, 1));
    const QString title = !w ? QString() : w->widget ? w->widget->windowTitle() : w->title;
    pushString(L, QStringLiteral("Window(%1)").arg(title));
    return 1;
}

int windowEq(lua_State* L)
{
    lua_pushboolean(L, checkWindowId(L, 1) == checkWindowId(L, 2));
    return 1;
}

// Window.new(props?) -> Window
int windowNew(lua_State* L)
{
    if (!lua_isnoneornil(L, 1))
        luaL_checktype(L, 1, LUA_TTABLE);
    GameSession* s = session(L);
    const int id = s->createWindow();
    GameWindowState& w = *s->window(id);
    w.title = "Window";
    w.background = QColor("#1e1e24");
    w.widget->setWindowTitle(w.title);
    w.widget->resize(400, 300);
    QPalette pal = w.widget->palette();
    pal.setColor(QPalette::Window, w.background);
    w.widget->setPalette(pal);

    pushWindow(L, id);
    const int self = lua_gettop(L);
    bool visible = true;
    if (lua_istable(L, 1)) {
        lua_pushnil(L);
        while (lua_next(L, 1) != 0) {
            if (lua_type(L, -2) == LUA_TSTRING) {
                const char* key = lua_tostring(L, -2);
                if (std::strcmp(key, "visible") == 0)
                    visible = lua_toboolean(L, -1);   // shown at the end
                else
                    setWindowField(L, self, w, key, lua_gettop(L));
            }
            lua_pop(L, 1);
        }
    }
    w.visible = visible;
    if (visible)
        w.fullscreen ? w.widget->showFullScreen() : w.widget->show();
    return 1;
}

} // namespace

void registerWindow(lua_State* L)
{
    luaL_newmetatable(L, WindowMeta);
    lua_pushcfunction(L, windowIndex, "__index");
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, windowNewIndex, "__newindex");
    lua_setfield(L, -2, "__newindex");
    lua_pushcfunction(L, windowToString, "__tostring");
    lua_setfield(L, -2, "__tostring");
    lua_pushcfunction(L, windowEq, "__eq");
    lua_setfield(L, -2, "__eq");
    lua_pushstring(L, "Window");
    lua_setfield(L, -2, "__type");
    lua_pop(L, 1);

    static const luaL_Reg lib[] = {
        {"new", windowNew},
        {nullptr, nullptr},
    };
    luaL_register(L, "Window", lib);
    lua_pop(L, 1);

    // game.window: registerGame runs first, so the table exists.
    lua_getglobal(L, "game");
    pushWindow(L, GameSession::MainWindowId);
    lua_setfield(L, -2, "window");
    lua_pop(L, 1);
}

} // namespace lumen::api
