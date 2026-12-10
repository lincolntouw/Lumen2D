// Widget type: real Qt widgets inside game windows.
//
//   local w = Window.new({ title = "Settings", width = 320, height = 200 })
//   local volume = w:add(Enum.Widget.Slider, { x = 20, y = 20, w = 200, min = 0, max = 100, value = 80 })
//   volume.changed:connect(function(v) print("volume", v) end)
//   local ok = w:add("Button", { text = "OK", x = 20, y = 60 })
//   ok.clicked:connect(function() w:close() end)
//
// game.window:add(...) puts the widget on top of the game itself (a HUD
// button, a chat box). A Luau Widget value is just an id into GameSession's
// widget list, like Entity. Widgets are deleted when the game stops or their
// window closes; using one after that is an error (check widget.alive).
//
// changed fires when the player changes a widget, not when a script sets
// its value (so a script can't loop on itself).

#include "core/api/ApiCommon.h"

#include "core/GameSession.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>

#include <cstring>

namespace lumen::api {
namespace {

constexpr const char* WidgetMeta = "Lumen.Widget";

// Same order as Enum.Widget in api/Enum.cpp.
enum class WidgetKind { Label, Button, TextBox, CheckBox, Slider, ProgressBar, Dropdown, List };
const char* kindName(int kind)
{
    static const char* names[] = {"Label", "Button", "TextBox", "CheckBox", "Slider", "ProgressBar", "Dropdown", "List"};
    return kind >= 0 && kind < 8 ? names[kind] : "Widget";
}

GameSession* session(lua_State* L) { return runtime(L)->session(); }

void pushWidget(lua_State* L, int id)
{
    *static_cast<int*>(lua_newuserdata(L, sizeof(int))) = id;
    luaL_getmetatable(L, WidgetMeta);
    lua_setmetatable(L, -2);
}

int checkWidgetId(lua_State* L, int idx)
{
    return *static_cast<int*>(luaL_checkudata(L, idx, WidgetMeta));
}

struct Live
{
    GameWidget* info;
    QWidget* w;
    WidgetKind kind;
};

Live checkLive(lua_State* L, int idx)
{
    GameWidget* gw = session(L)->widget(checkWidgetId(L, idx));
    if (!gw || !gw->widget)
        luaL_error(L, "this widget has been destroyed (its window closed, or widget:destroy())");
    return {gw, gw->widget, WidgetKind(gw->kind)};
}

[[noreturn]] void noProperty(lua_State* L, WidgetKind kind, const char* key)
{
    luaL_error(L, "%s has no property '%s'", kindName(int(kind)), key);
    throw 0;   // not reached (luaL_error doesn't return)
}

QStringList checkStringList(lua_State* L, int v)
{
    luaL_checktype(L, v, LUA_TTABLE);
    QStringList out;
    const int n = lua_objlen(L, v);
    for (int i = 1; i <= n; ++i) {
        lua_rawgeti(L, v, i);
        size_t len = 0;
        const char* s = luaL_tolstring(L, -1, &len);   // numbers etc. become text
        out << QString::fromUtf8(s, int(len));
        lua_pop(L, 2);
    }
    return out;
}

void setFontSize(QWidget* w, double size)
{
    QFont f = w->font();
    f.setPixelSize(std::max(1, int(std::lround(size))));
    w->setFont(f);
}

// The "value" of the kinds that have one.
int valueOf(const Live& l)
{
    switch (l.kind) {
    case WidgetKind::Slider:      return static_cast<QSlider*>(l.w)->value();
    case WidgetKind::ProgressBar: return static_cast<QProgressBar*>(l.w)->value();
    default:                      return 0;
    }
}

int selectedOf(const Live& l)   // 1-based, 0 = none
{
    if (l.kind == WidgetKind::Dropdown) return static_cast<QComboBox*>(l.w)->currentIndex() + 1;
    if (l.kind == WidgetKind::List)     return static_cast<QListWidget*>(l.w)->currentRow() + 1;
    return 0;
}

QString selectedTextOf(const Live& l)
{
    if (l.kind == WidgetKind::Dropdown) return static_cast<QComboBox*>(l.w)->currentText();
    if (l.kind == WidgetKind::List) {
        const QListWidgetItem* item = static_cast<QListWidget*>(l.w)->currentItem();
        return item ? item->text() : QString();
    }
    return {};
}

void setWidgetField(lua_State* L, const Live& l, const char* key, int v)
{
    auto is = [key](const char* k) { return std::strcmp(key, k) == 0; };
    QWidget* w = l.w;
    const QSignalBlocker quiet(w);   // script changes don't fire onChanged

    if (is("x") || is("y")) {
        QPoint p = w->pos();
        is("x") ? p.setX(int(luaL_checknumber(L, v))) : p.setY(int(luaL_checknumber(L, v)));
        w->move(p);
    } else if (is("w") || is("h")) {
        QSize s = w->size();
        const int n = std::max(1, int(luaL_checknumber(L, v)));
        is("w") ? s.setWidth(n) : s.setHeight(n);
        w->resize(s);
    } else if (is("visible")) {
        w->setVisible(luaL_checkboolean(L, v));
    } else if (is("enabled")) {
        w->setEnabled(luaL_checkboolean(L, v));
    } else if (is("tooltip")) {
        w->setToolTip(checkQString(L, v));
    } else if (is("fontSize")) {
        setFontSize(w, luaL_checknumber(L, v));
    } else if (is("textColor")) {
        QPalette pal = w->palette();
        const QColor c = checkColor(L, v);
        for (auto role : {QPalette::WindowText, QPalette::ButtonText, QPalette::Text})
            pal.setColor(role, c);
        w->setPalette(pal);
    } else if (is("text")) {
        const QString text = lua_isnil(L, v) ? QString() : checkQString(L, v);
        switch (l.kind) {
        case WidgetKind::Label:       static_cast<QLabel*>(w)->setText(text); break;
        case WidgetKind::Button:      static_cast<QPushButton*>(w)->setText(text); break;
        case WidgetKind::TextBox:     static_cast<QLineEdit*>(w)->setText(text); break;
        case WidgetKind::CheckBox:    static_cast<QCheckBox*>(w)->setText(text); break;
        case WidgetKind::ProgressBar: static_cast<QProgressBar*>(w)->setFormat(text.isEmpty() ? "%p%" : text); break;
        default: noProperty(L, l.kind, key);
        }
    } else if (is("align") && l.kind == WidgetKind::Label) {
        const int a = checkEnumItem(L, v, EnumId::XAlignment, key);
        static_cast<QLabel*>(w)->setAlignment((a == 0 ? Qt::AlignLeft : a == 2 ? Qt::AlignRight : Qt::AlignHCenter) | Qt::AlignVCenter);
    } else if (is("placeholder") && l.kind == WidgetKind::TextBox) {
        static_cast<QLineEdit*>(w)->setPlaceholderText(checkQString(L, v));
    } else if (is("password") && l.kind == WidgetKind::TextBox) {
        static_cast<QLineEdit*>(w)->setEchoMode(luaL_checkboolean(L, v) ? QLineEdit::Password : QLineEdit::Normal);
    } else if (is("maxLength") && l.kind == WidgetKind::TextBox) {
        static_cast<QLineEdit*>(w)->setMaxLength(std::max(1, int(luaL_checkinteger(L, v))));
    } else if (is("checked") && l.kind == WidgetKind::CheckBox) {
        static_cast<QCheckBox*>(w)->setChecked(luaL_checkboolean(L, v));
    } else if ((is("value") || is("min") || is("max")) && (l.kind == WidgetKind::Slider || l.kind == WidgetKind::ProgressBar)) {
        const int n = int(std::lround(luaL_checknumber(L, v)));
        auto apply = [&](auto* bar) {
            if (is("value")) bar->setValue(std::clamp(n, bar->minimum(), bar->maximum()));
            else if (is("min")) bar->setMinimum(n);
            else bar->setMaximum(n);
        };
        if (l.kind == WidgetKind::Slider) apply(static_cast<QSlider*>(w));
        else apply(static_cast<QProgressBar*>(w));
    } else if (is("items") && (l.kind == WidgetKind::Dropdown || l.kind == WidgetKind::List)) {
        const QStringList items = checkStringList(L, v);
        if (l.kind == WidgetKind::Dropdown) {
            auto* box = static_cast<QComboBox*>(w);
            box->clear();
            box->addItems(items);
        } else {
            auto* list = static_cast<QListWidget*>(w);
            list->clear();
            list->addItems(items);
        }
    } else if (is("selected") && (l.kind == WidgetKind::Dropdown || l.kind == WidgetKind::List)) {
        const int i = int(luaL_checkinteger(L, v)) - 1;   // 0 (or less) = none
        if (l.kind == WidgetKind::Dropdown) static_cast<QComboBox*>(w)->setCurrentIndex(std::max(-1, i));
        else static_cast<QListWidget*>(w)->setCurrentRow(std::max(-1, i));
    } else if (is("kind") || is("window") || is("alive") || is("selectedText")) {
        luaL_error(L, "Widget.%s is read-only", key);
    } else {
        noProperty(L, l.kind, key);
    }
}

// ------------------------------------------------------------ events

enum class Event { Click, Changed, Submit };

// widget.clicked / changed / submitted. The Qt connection that fires it is
// made with the signal, the first time a script reads it.
int widgetSignal(lua_State* L, int idx, Event event)
{
    const Live l = checkLive(L, idx);
    static const SignalEvent kinds[] = {SignalEvent::Clicked, SignalEvent::Changed, SignalEvent::Submitted};
    const bool fits = event == Event::Click ? l.kind == WidgetKind::Button
                    : event == Event::Submit ? l.kind == WidgetKind::TextBox
                    : (l.kind == WidgetKind::TextBox || l.kind == WidgetKind::CheckBox || l.kind == WidgetKind::Slider
                       || l.kind == WidgetKind::Dropdown || l.kind == WidgetKind::List);
    if (!fits) {
        if (event == Event::Click)
            luaL_error(L, "%s has no clicked signal (only Button does)", kindName(int(l.kind)));
        if (event == Event::Submit)
            luaL_error(L, "%s has no submitted signal (only TextBox does)", kindName(int(l.kind)));
        luaL_error(L, "%s has no changed signal", kindName(int(l.kind)));
    }
    LuauRuntime* rt = runtime(L);
    bool created = false;
    const int signal = rt->signalFor(SignalOwner::Widget, checkWidgetId(L, idx), kinds[int(event)], &created);
    if (!created)
        return signal;

    QWidget* w = l.w;
    auto fire = [rt, signal](LuauRuntime::PushArgs args = {}) { rt->fire(signal, args); };
    auto pushText = [](const QString& s) {
        return [s](lua_State* L) { const QByteArray b = s.toUtf8(); lua_pushlstring(L, b.constData(), b.size()); return 1; };
    };
    auto pushIndexAndText = [](int i, const QString& text) {
        return [i, text](lua_State* L) {
            lua_pushinteger(L, i + 1);
            const QByteArray b = text.toUtf8();
            lua_pushlstring(L, b.constData(), b.size());
            return 2;
        };
    };

    switch (event) {
    case Event::Click:
        QObject::connect(static_cast<QPushButton*>(w), &QPushButton::clicked, w, [fire] { fire(); });
        break;
    case Event::Submit:
        QObject::connect(static_cast<QLineEdit*>(w), &QLineEdit::returnPressed, w, [fire, pushText, w] {
            fire(pushText(static_cast<QLineEdit*>(w)->text()));
        });
        break;
    case Event::Changed:
        switch (l.kind) {
        case WidgetKind::TextBox:
            QObject::connect(static_cast<QLineEdit*>(w), &QLineEdit::textEdited, w,
                             [fire, pushText](const QString& t) { fire(pushText(t)); });
            break;
        case WidgetKind::CheckBox:
            QObject::connect(static_cast<QCheckBox*>(w), &QCheckBox::toggled, w, [fire](bool on) {
                fire([on](lua_State* L) { lua_pushboolean(L, on); return 1; });
            });
            break;
        case WidgetKind::Slider:
            QObject::connect(static_cast<QSlider*>(w), &QSlider::valueChanged, w, [fire](int v) {
                fire([v](lua_State* L) { lua_pushnumber(L, v); return 1; });
            });
            break;
        case WidgetKind::Dropdown:
            QObject::connect(static_cast<QComboBox*>(w), qOverload<int>(&QComboBox::activated), w,
                             [fire, pushIndexAndText, w](int i) {
                fire(pushIndexAndText(i, static_cast<QComboBox*>(w)->itemText(i)));
            });
            break;
        case WidgetKind::List:
            QObject::connect(static_cast<QListWidget*>(w), &QListWidget::currentRowChanged, w,
                             [fire, pushIndexAndText, w](int row) {
                const QListWidgetItem* item = static_cast<QListWidget*>(w)->item(row);
                fire(pushIndexAndText(row, item ? item->text() : QString()));
            });
            break;
        default:
            break;
        }
        break;
    }
    return signal;
}

// The older widget:onClick(fn) style -> Connection.
int widgetOnClick(lua_State* L) { return connectSignal(L, widgetSignal(L, 1, Event::Click), 2); }
int widgetOnChanged(lua_State* L) { return connectSignal(L, widgetSignal(L, 1, Event::Changed), 2); }
int widgetOnSubmit(lua_State* L) { return connectSignal(L, widgetSignal(L, 1, Event::Submit), 2); }

int widgetDestroy(lua_State* L)
{
    runtime(L)->dropSignalsOf(SignalOwner::Widget, checkWidgetId(L, 1));
    session(L)->removeWidget(checkWidgetId(L, 1));
    return 0;
}

int widgetFocus(lua_State* L)
{
    const Live l = checkLive(L, 1);
    l.w->setFocus();
    return 0;
}

// ------------------------------------------------------------ metamethods

int widgetIndex(lua_State* L)
{
    const char* key = luaL_checkstring(L, 2);
    auto is = [key](const char* k) { return std::strcmp(key, k) == 0; };
    static const luaL_Reg methods[] = {
        {"onClick", widgetOnClick}, {"onChanged", widgetOnChanged}, {"onSubmit", widgetOnSubmit},
        {"destroy", widgetDestroy}, {"focus", widgetFocus}, {nullptr, nullptr},
    };
    for (const luaL_Reg* m = methods; m->name; ++m)
        if (is(m->name)) {
            lua_pushcfunction(L, m->func, m->name);
            return 1;
        }
    if (is("clicked"))   { pushSignal(L, widgetSignal(L, 1, Event::Click)); return 1; }
    if (is("changed"))   { pushSignal(L, widgetSignal(L, 1, Event::Changed)); return 1; }
    if (is("submitted")) { pushSignal(L, widgetSignal(L, 1, Event::Submit)); return 1; }
    if (is("alive")) {
        GameWidget* gw = session(L)->widget(checkWidgetId(L, 1));
        lua_pushboolean(L, gw && gw->widget);
        return 1;
    }

    const Live l = checkLive(L, 1);
    QWidget* w = l.w;
    if (is("kind"))           pushEnumItem(L, EnumId::Widget, int(l.kind));
    else if (is("x"))         lua_pushnumber(L, w->x());
    else if (is("y"))         lua_pushnumber(L, w->y());
    else if (is("w"))         lua_pushnumber(L, w->width());
    else if (is("h"))         lua_pushnumber(L, w->height());
    else if (is("visible"))   lua_pushboolean(L, !w->isHidden());
    else if (is("enabled"))   lua_pushboolean(L, w->isEnabled());
    else if (is("tooltip"))   pushString(L, w->toolTip());
    else if (is("fontSize"))  lua_pushnumber(L, w->font().pixelSize() > 0 ? w->font().pixelSize() : w->fontInfo().pixelSize());
    else if (is("text")) {
        switch (l.kind) {
        case WidgetKind::Label:       pushString(L, static_cast<QLabel*>(w)->text()); break;
        case WidgetKind::Button:      pushString(L, static_cast<QPushButton*>(w)->text()); break;
        case WidgetKind::TextBox:     pushString(L, static_cast<QLineEdit*>(w)->text()); break;
        case WidgetKind::CheckBox:    pushString(L, static_cast<QCheckBox*>(w)->text()); break;
        case WidgetKind::ProgressBar: pushString(L, static_cast<QProgressBar*>(w)->format()); break;
        default: noProperty(L, l.kind, key);
        }
    }
    else if (is("placeholder") && l.kind == WidgetKind::TextBox) pushString(L, static_cast<QLineEdit*>(w)->placeholderText());
    else if (is("password") && l.kind == WidgetKind::TextBox) lua_pushboolean(L, static_cast<QLineEdit*>(w)->echoMode() == QLineEdit::Password);
    else if (is("checked") && l.kind == WidgetKind::CheckBox) lua_pushboolean(L, static_cast<QCheckBox*>(w)->isChecked());
    else if (is("value") && (l.kind == WidgetKind::Slider || l.kind == WidgetKind::ProgressBar)) lua_pushnumber(L, valueOf(l));
    else if ((is("min") || is("max")) && l.kind == WidgetKind::Slider) {
        auto* s = static_cast<QSlider*>(w);
        lua_pushnumber(L, is("min") ? s->minimum() : s->maximum());
    }
    else if ((is("min") || is("max")) && l.kind == WidgetKind::ProgressBar) {
        auto* s = static_cast<QProgressBar*>(w);
        lua_pushnumber(L, is("min") ? s->minimum() : s->maximum());
    }
    else if (is("selected") && (l.kind == WidgetKind::Dropdown || l.kind == WidgetKind::List)) lua_pushinteger(L, selectedOf(l));
    else if (is("selectedText") && (l.kind == WidgetKind::Dropdown || l.kind == WidgetKind::List)) pushString(L, selectedTextOf(l));
    else if (is("items") && (l.kind == WidgetKind::Dropdown || l.kind == WidgetKind::List)) {
        QStringList items;
        if (l.kind == WidgetKind::Dropdown) {
            auto* box = static_cast<QComboBox*>(w);
            for (int i = 0; i < box->count(); ++i) items << box->itemText(i);
        } else {
            auto* list = static_cast<QListWidget*>(w);
            for (int i = 0; i < list->count(); ++i) items << list->item(i)->text();
        }
        lua_createtable(L, int(items.size()), 0);
        for (int i = 0; i < items.size(); ++i) {
            pushString(L, items[i]);
            lua_rawseti(L, -2, i + 1);
        }
    }
    else noProperty(L, l.kind, key);
    return 1;
}

int widgetNewIndex(lua_State* L)
{
    const Live l = checkLive(L, 1);
    setWidgetField(L, l, luaL_checkstring(L, 2), 3);
    return 0;
}

int widgetToString(lua_State* L)
{
    GameWidget* gw = session(L)->widget(checkWidgetId(L, 1));
    pushString(L, QStringLiteral("Widget(%1%2)").arg(kindName(gw ? gw->kind : -1), gw && gw->widget ? "" : ", destroyed"));
    return 1;
}

int widgetEq(lua_State* L)
{
    lua_pushboolean(L, checkWidgetId(L, 1) == checkWidgetId(L, 2));
    return 1;
}

QWidget* makeWidget(WidgetKind kind, QWidget* parent, bool onGame)
{
    QWidget* w = nullptr;
    switch (kind) {
    case WidgetKind::Label: {
        auto* label = new QLabel(parent);
        label->setWordWrap(true);
        w = label;
        break;
    }
    case WidgetKind::Button:      w = new QPushButton("Button", parent); break;
    case WidgetKind::TextBox:     w = new QLineEdit(parent); break;
    case WidgetKind::CheckBox:    w = new QCheckBox(parent); break;
    case WidgetKind::Slider: {
        auto* s = new QSlider(Qt::Horizontal, parent);
        s->setRange(0, 100);
        w = s;
        break;
    }
    case WidgetKind::ProgressBar: {
        auto* p = new QProgressBar(parent);
        p->setRange(0, 100);
        p->setValue(0);
        w = p;
        break;
    }
    case WidgetKind::Dropdown:    w = new QComboBox(parent); break;
    case WidgetKind::List:        w = new QListWidget(parent); break;
    }
    // On top of the game, only text boxes take the keyboard: clicking a
    // button mustn't stop the arrow keys from reaching the game.
    if (onGame && kind != WidgetKind::TextBox)
        w->setFocusPolicy(Qt::NoFocus);
    return w;
}

} // namespace

// window:add(kind, props?) -> Widget   (kind: Enum.Widget.Button or "Button")
int windowAddWidget(lua_State* L, int windowId)
{
    const WidgetKind kind = WidgetKind(checkEnumItem(L, 2, EnumId::Widget, "kind"));
    if (!lua_isnoneornil(L, 3))
        luaL_checktype(L, 3, LUA_TTABLE);
    GameSession* s = session(L);
    QWidget* parent = s->widgetParent(windowId);
    if (!parent)
        luaL_error(L, "can't add widgets to this window (it has been closed)");
    const bool onGame = windowId == GameSession::MainWindowId;
    QWidget* w = makeWidget(kind, parent, onGame);
    if (onGame && kind == WidgetKind::TextBox) {
        // Enter gives the keyboard back to the game.
        QObject::connect(static_cast<QLineEdit*>(w), &QLineEdit::returnPressed, w, [parent] { parent->setFocus(); });
    }
    const int id = s->addWidget(w, windowId, int(kind));
    pushWidget(L, id);
    const int self = lua_gettop(L);

    bool sized = false, visible = true;
    if (lua_istable(L, 3)) {
        const Live l{s->widget(id), w, kind};
        lua_pushnil(L);
        while (lua_next(L, 3) != 0) {
            if (lua_type(L, -2) == LUA_TSTRING) {
                const char* key = lua_tostring(L, -2);
                if (std::strcmp(key, "visible") == 0) {
                    visible = lua_toboolean(L, -1);
                } else {
                    if (std::strcmp(key, "w") == 0 || std::strcmp(key, "h") == 0)
                        sized = true;
                    setWidgetField(L, l, key, lua_gettop(L));
                }
            }
            lua_pop(L, 1);
        }
    }
    if (!sized) {
        w->adjustSize();
        if (kind == WidgetKind::Slider || kind == WidgetKind::ProgressBar || kind == WidgetKind::TextBox)
            w->resize(std::max(w->width(), 160), w->height());
        if (kind == WidgetKind::List)
            w->resize(160, 120);
    }
    w->setVisible(visible);
    if (visible)
        w->raise();
    lua_settop(L, self);
    return 1;
}

void registerWidget(lua_State* L)
{
    luaL_newmetatable(L, WidgetMeta);
    lua_pushcfunction(L, widgetIndex, "__index");
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, widgetNewIndex, "__newindex");
    lua_setfield(L, -2, "__newindex");
    lua_pushcfunction(L, widgetToString, "__tostring");
    lua_setfield(L, -2, "__tostring");
    lua_pushcfunction(L, widgetEq, "__eq");
    lua_setfield(L, -2, "__eq");
    lua_pushstring(L, "Widget");
    lua_setfield(L, -2, "__type");   // typeof(w) == "Widget"
    lua_pop(L, 1);
}

} // namespace lumen::api
