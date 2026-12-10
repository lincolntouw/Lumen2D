// input library: keyboard and mouse.
//
// Polling, any time:      input.isKeyDown("Space"), input.isMouseDown("Right"),
//                         input.mousePosition()
// This frame only:        input.wasKeyPressed("Space"), wasKeyReleased,
//                         wasMousePressed, wasMouseReleased, wheelDelta()
// Events (Signals):       input.keyPressed:connect(function(key) ... end)
//                         keyReleased(key), mousePressed(button, x, y),
//                         mouseReleased(button, x, y), mouseMoved(x, y),
//                         wheelScrolled(delta)
// The events are fired at the start of a frame, before game.updated
// (LuauRuntime::dispatchInput); GameView queues them in InputState.

#include "core/api/ApiCommon.h"

#include "core/GameSession.h"

#include <QHash>
#include <QKeySequence>

namespace lumen::api {
namespace {

// "Left", "Space", "A", "F1" ... -> Qt::Key (0 if unknown)
int keyFromName(const QString& name)
{
    static QHash<QString, int> cache;
    auto it = cache.constFind(name);
    if (it != cache.constEnd())
        return *it;

    int key = 0;
    const QKeySequence seq = QKeySequence::fromString(name, QKeySequence::PortableText);
    if (seq.count() == 1)
        key = seq[0].key();
    // Modifier keys on their own aren't key sequences, and keyName's longer
    // names ("Escape", "PageUp") aren't Qt's.
    static const QHash<QString, int> extra = {
        {"shift", Qt::Key_Shift}, {"ctrl", Qt::Key_Control}, {"control", Qt::Key_Control},
        {"alt", Qt::Key_Alt}, {"meta", Qt::Key_Meta}, {"capslock", Qt::Key_CapsLock},
        {"escape", Qt::Key_Escape}, {"delete", Qt::Key_Delete}, {"insert", Qt::Key_Insert},
        {"pageup", Qt::Key_PageUp}, {"pagedown", Qt::Key_PageDown},
    };
    if (const auto m = extra.constFind(name.toLower()); m != extra.constEnd())
        key = *m;
    cache.insert(name, key);
    return key;
}

int checkKey(lua_State* L, int idx)
{
    const int key = keyFromName(checkQString(L, idx));
    if (key == 0)
        luaL_error(L, "unknown key name '%s' (try \"A\", \"Space\", \"Left\", \"Shift\", \"F1\")", lua_tostring(L, idx));
    return key;
}

// "Left" (the default), "Right", "Middle" -> Qt::MouseButton
int checkButton(lua_State* L, int idx)
{
    if (lua_isnoneornil(L, idx))
        return Qt::LeftButton;
    const QString name = checkQString(L, idx).toLower();
    if (name == "left") return Qt::LeftButton;
    if (name == "right") return Qt::RightButton;
    if (name == "middle") return Qt::MiddleButton;
    luaL_error(L, "unknown mouse button '%s' (use \"Left\", \"Right\" or \"Middle\")", lua_tostring(L, idx));
    return 0;
}

InputState& state(lua_State* L) { return runtime(L)->session()->input(); }

int inputIsKeyDown(lua_State* L)
{
    lua_pushboolean(L, state(L).keysDown.contains(checkKey(L, 1)));
    return 1;
}

int inputWasKeyPressed(lua_State* L)
{
    lua_pushboolean(L, state(L).keysPressed.contains(checkKey(L, 1)));
    return 1;
}

int inputWasKeyReleased(lua_State* L)
{
    lua_pushboolean(L, state(L).keysReleased.contains(checkKey(L, 1)));
    return 1;
}

// input.isMouseDown(button = "Left")
int inputIsMouseDown(lua_State* L)
{
    const int button = checkButton(L, 1);
    const InputState& s = state(L);
    lua_pushboolean(L, button == Qt::LeftButton ? s.mouseDown : s.buttonsDown.contains(button));
    return 1;
}

int inputWasMousePressed(lua_State* L)
{
    lua_pushboolean(L, state(L).buttonsPressed.contains(checkButton(L, 1)));
    return 1;
}

int inputWasMouseReleased(lua_State* L)
{
    lua_pushboolean(L, state(L).buttonsReleased.contains(checkButton(L, 1)));
    return 1;
}

// input.wheelDelta() -> wheel notches turned this frame (+ = up / away from you)
int inputWheelDelta(lua_State* L)
{
    lua_pushnumber(L, state(L).wheel);
    return 1;
}

int inputMousePosition(lua_State* L)
{
    const QPointF p = state(L).mouseWorld;
    lua_pushnumber(L, p.x());
    lua_pushnumber(L, p.y());
    return 2;
}

int inputMouseScreenPosition(lua_State* L)
{
    const QPointF p = state(L).mouseScreen;
    lua_pushnumber(L, p.x());
    lua_pushnumber(L, p.y());
    return 2;
}

} // namespace

QString keyName(int qtKey)
{
    switch (qtKey) {
    case Qt::Key_Shift:    return QStringLiteral("Shift");
    case Qt::Key_Control:  return QStringLiteral("Ctrl");
    case Qt::Key_Alt:      return QStringLiteral("Alt");
    case Qt::Key_Meta:     return QStringLiteral("Meta");
    case Qt::Key_CapsLock: return QStringLiteral("CapsLock");
    case Qt::Key_Escape:   return QStringLiteral("Escape");
    case Qt::Key_Delete:   return QStringLiteral("Delete");
    case Qt::Key_Insert:   return QStringLiteral("Insert");
    case Qt::Key_PageUp:   return QStringLiteral("PageUp");
    case Qt::Key_PageDown: return QStringLiteral("PageDown");
    default: break;
    }
    const QString name = QKeySequence(qtKey).toString(QKeySequence::PortableText);
    return name.isEmpty() ? QStringLiteral("Unknown") : name;
}

QString mouseButtonName(int qtButton)
{
    switch (qtButton) {
    case Qt::LeftButton:   return QStringLiteral("Left");
    case Qt::RightButton:  return QStringLiteral("Right");
    case Qt::MiddleButton: return QStringLiteral("Middle");
    default:               return QStringLiteral("Other");
    }
}

void registerInput(lua_State* L)
{
    static const luaL_Reg lib[] = {
        {"isKeyDown", inputIsKeyDown},
        {"wasKeyPressed", inputWasKeyPressed},
        {"wasKeyReleased", inputWasKeyReleased},
        {"isMouseDown", inputIsMouseDown},
        {"wasMousePressed", inputWasMousePressed},
        {"wasMouseReleased", inputWasMouseReleased},
        {"wheelDelta", inputWheelDelta},
        {"mousePosition", inputMousePosition},
        {"mouseScreenPosition", inputMouseScreenPosition},
        {nullptr, nullptr},
    };
    luaL_register(L, "input", lib);
    static const struct { const char* name; SignalEvent event; } named[] = {
        {"keyPressed", SignalEvent::KeyPressed},       {"keyReleased", SignalEvent::KeyReleased},
        {"mousePressed", SignalEvent::MousePressed},   {"mouseReleased", SignalEvent::MouseReleased},
        {"mouseMoved", SignalEvent::MouseMoved},       {"wheelScrolled", SignalEvent::WheelScrolled},
    };
    LuauRuntime* rt = runtime(L);
    for (const auto& s : named) {
        pushSignal(L, rt->signalFor(SignalOwner::Input, 0, s.event));
        lua_setfield(L, -2, s.name);
    }
    lua_pop(L, 1);
}

} // namespace lumen::api
