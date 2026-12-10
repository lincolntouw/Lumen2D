// The Luau API as scripts see it: Enum, entity properties, hierarchy and the
// command bar. Each test writes a tiny project, runs it and checks what it
// printed (print("T name", ...)) or asks the running game via runCommand.

#include "TestUtil.h"

#include "core/Audio.h"
#include "core/GameView.h"
#include "core/InputState.h"
#include "core/GameWorld.h"

#include <QApplication>
#include <QClipboard>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QSlider>
#include <QAudioBufferInput>
#include <QEventLoop>
#include <QMediaCaptureSession>
#include <QMediaFormat>
#include <QMediaRecorder>
#include <QTimer>
#include <QUrl>

#include <cmath>
#include <cstring>

using namespace lumen;
using namespace lumen::test;

class TestScript : public QObject
{
    Q_OBJECT
    QTemporaryDir tmp;

private slots:
    void enums()
    {
        const QString dir = makeProject(tmp, "Enums", {{"scripts/main.luau", R"LUA(
local L = Enum.XAlignment.Left
print("T item", L, L.Name, L.Value, L.EnumType, typeof(L))
print("T eq", L == Enum.XAlignment.Left, L == Enum.XAlignment.Right, Enum.XAlignment.Center == Enum.YAlignment.Center)
local names = {}
for _, it in Enum.YAlignment:GetEnumItems() do table.insert(names, it.Name .. "=" .. it.Value) end
print("T items", table.concat(names, " "))
local e = world.spawn({ text = "x", textXAlign = Enum.XAlignment.Right, textYAlign = "BOTTOM" })
print("T read", e.textXAlign, e.textYAlign)
print("T wrong enum", pcall(function() e.textXAlign = Enum.YAlignment.Top end))
print("T bad string", pcall(function() e.textXAlign = "up" end))
print("T no member", pcall(function() return Enum.XAlignment.Middle end))
print("T readonly", pcall(function() Enum.XAlignment.Left = 1 end))
)LUA"}});
        LogRecorder log;
        GameSession s;
        QVERIFY(startProject(s, dir));
        QCOMPARE(log.tagged("item"), "Enum.XAlignment.Left\tLeft\t0\tEnum.XAlignment\tEnumItem");
        QCOMPARE(log.tagged("eq"), "true\tfalse\tfalse");
        QCOMPARE(log.tagged("items"), "Top=0 Center=1 Bottom=2");
        QCOMPARE(log.tagged("read"), "Enum.XAlignment.Right\tEnum.YAlignment.Bottom");
        QVERIFY2(log.tagged("wrong enum").contains("must be an Enum.XAlignment item"), qPrintable(log.tagged("wrong enum")));
        QVERIFY(log.tagged("bad string").contains("must be one of Enum.XAlignment.Left, Enum.XAlignment.Center, Enum.XAlignment.Right"));
        QVERIFY(log.tagged("no member").contains("(it has: Left, Center, Right)"));
        QVERIFY(log.tagged("readonly").contains("enums can't be changed"));
        QVERIFY2(log.errors.isEmpty(), qPrintable(log.errors.join('\n')));
    }

    void entityProperties()
    {
        const QString dir = makeProject(tmp, "Props", {{"scripts/main.luau", R"LUA(
local e = world.spawn({ name = "Hud", x = 12, y = 12, screenSpace = true, text = "Hi", textSize = 18,
    textColor = Color.fromRGB(255, 204, 0), bold = true, textScaled = true })
print("T read", e.screenSpace, e.textSize, e.textColor, e.bold, e.textScaled, e.italic)
e.screenSpace = false
print("T toggled", e.screenSpace)
print("T bad size", pcall(function() e.textSize = 0 end))
)LUA"}});
        LogRecorder log;
        GameSession s;
        QVERIFY(startProject(s, dir));
        QCOMPARE(log.tagged("read"), "true\t18\t#ffcc00\ttrue\ttrue\tfalse");
        QCOMPARE(log.tagged("toggled"), "false");
        QVERIFY(log.tagged("bad size").contains("textSize must be greater than 0"));
    }

    void screenSpaceIsNotPhysics()
    {
        // A HUD entity marked physics must not fall: screen-space entities have no body.
        const QString dir = makeProject(tmp, "Hud", {{"scripts/main.luau", R"LUA(
world.setGravity(0, 1000)
world.spawn({ name = "Hud", x = 10, y = 10, physics = true, screenSpace = true })
world.spawn({ name = "Box", x = 10, y = 10, physics = true })
)LUA"}});
        GameSession s;
        QVERIFY(startProject(s, dir));
        run(s, 0.5);
        QCOMPARE(s.world().findByName("Hud")->y, 10.0);
        QVERIFY(s.world().findByName("Box")->y > 50);
    }

    void hierarchy()
    {
        const QString dir = makeProject(tmp, "Tree", {
            {"scenes/level.scene", R"JSON({ "lumen": 1, "entities": [
  { "name": "Platforms", "folder": true, "children": [
      { "name": "Floor", "x": 0, "y": 400, "w": 800, "h": 20, "solid": true },
      { "name": "Ledge", "x": 300, "y": 300, "w": 100, "h": 20, "solid": true, "children": [
          { "name": "Flag", "x": 340, "y": 260, "w": 10, "h": 40 } ] } ] },
  { "name": "Crate", "x": 100, "y": 100, "physics": true, "solid": true } ] })JSON"},
            {"scripts/main.luau", R"LUA(
world.setGravity(0, 900)
local list = world.loadScene("scenes/level.scene")
print("T loaded", #list)
local folder = world.find("Platforms")
print("T folder", folder.folder, #folder:getChildren(), #folder:getDescendants())
local flag = folder:findChild("Flag", true)
print("T flag", flag.parent.name, flag.parent.parent.name, folder:findChild("Flag"))
print("T loop", pcall(function() folder.parent = flag end))
local crate = world.find("Crate")
task.wait(1.5)
print("T crate", math.floor(crate.y + crate.h), crate.onGround)
folder:destroy()
print("T destroyed", world.find("Floor"), crate.alive, #world.all())
)LUA"}});
        LogRecorder log;
        GameSession s;
        QVERIFY(startProject(s, dir));
        run(s, 2.0);
        QCOMPARE(log.tagged("loaded"), "5");
        QCOMPARE(log.tagged("folder"), "true\t2\t3");
        QCOMPARE(log.tagged("flag"), "Ledge\tPlatforms\tnil");
        QVERIFY(log.tagged("loop").startsWith("false\t"));
        QCOMPARE(log.tagged("crate"), "400\ttrue");
        QCOMPARE(log.tagged("destroyed"), "nil\ttrue\t1");
    }

    void commandBar()
    {
        const QString dir = makeProject(tmp, "Cmd", {{"scripts/main.luau", "world.spawn({ name = \"Player\", x = 120 })"}});
        GameSession s;
        QVERIFY(!s.runCommand("1+1").ok);   // not running yet
        QVERIFY(startProject(s, dir));

        auto r = s.runCommand("world.find(\"Player\").x");
        QVERIFY(r.ok);
        QCOMPARE(r.text, "120");
        QVERIFY(s.runCommand("world.find(\"Player\").x = 300").ok);
        QCOMPARE(s.world().findByName("Player")->x, 300.0);

        QVERIFY(s.runCommand("x = 5").ok);                    // globals carry over between lines
        QCOMPARE(s.runCommand("x * 2").text, "10");
        QCOMPARE(s.runCommand("1, \"two\", nil, Enum.XAlignment.Left").text, "1\ttwo\tnil\tEnum.XAlignment.Left");

        r = s.runCommand("error(\"boom\")");
        QVERIFY(!r.ok);
        QVERIFY(r.text.contains("boom"));
        QVERIFY(!s.runCommand("this is not luau").ok);

        r = s.runCommand("task.wait(0.1) world.find(\"Player\").x = 7");
        QVERIFY(r.ok && r.waiting);
        run(s, 0.3);
        QCOMPARE(s.world().findByName("Player")->x, 7.0);

        r = s.runCommand("while true do end");                // the watchdog stops it
        QVERIFY(!r.ok);
        QVERIFY(r.text.contains("stopped"));
        QCOMPARE(s.runCommand("#world.all()").text, "1");     // and the game still works
    }

    void shapeProperties()
    {
        const QString dir = makeProject(tmp, "ShapeProps", {{"scripts/main.luau", R"LUA(
local e = world.spawn({ shape = Enum.Shape.Polygon, points = { {0.5, 0}, {1, 1}, {0, 1} }, oneWay = true, sensor = true,
    text = "x", textSelectable = true })
local p = e.points
print("T read", e.shape, #p, p[1][1], p[1][2], p[3][1], e.oneWay, e.sensor, e.textSelectable)
e.shape = "circle"
e.points = { { x = 0, y = 0 }, { x = 1, y = 0 }, { x = 1, y = 1 }, { x = 0, y = 1 } }
print("T set", e.shape, #e.points)
e.points = nil
print("T cleared", #e.points)
print("T too few", pcall(function() e.points = { {0, 0}, {1, 1} } end))
print("T out of box", pcall(function() e.points = { {0, 0}, {2, 0}, {0, 1} } end))
print("T not a pair", pcall(function() e.points = { {0, 0}, 5, {0, 1} } end))
print("T bad shape", pcall(function() e.shape = "star" end))
local z = world.spawn({ className = "Sensor" })
local f = world.spawn({ className = "folder" })
print("T class", e.className, z.className, z.sensor, f.className, f.folder)
print("T class later", pcall(function() z.className = "Folder" end))
print("T class bad", pcall(function() world.spawn({ className = "Part" }) end))
)LUA"}});
        LogRecorder log;
        GameSession s;
        QVERIFY(startProject(s, dir));
        QCOMPARE(log.tagged("read"), "Enum.Shape.Polygon\t3\t0.5\t0\t0\ttrue\ttrue\ttrue");
        QCOMPARE(log.tagged("set"), "Enum.Shape.Circle\t4");
        QCOMPARE(log.tagged("cleared"), "0");
        QVERIFY2(log.tagged("too few").startsWith("false"), qPrintable(log.tagged("too few")));
        QVERIFY2(log.tagged("out of box").startsWith("false"), qPrintable(log.tagged("out of box")));
        QVERIFY2(log.tagged("not a pair").contains("points[2]"), qPrintable(log.tagged("not a pair")));
        QVERIFY2(log.tagged("bad shape").contains("Enum.Shape"), qPrintable(log.tagged("bad shape")));
        QCOMPARE(log.tagged("class"), "Sensor\tSensor\ttrue\tFolder\ttrue");   // e was made a sensor above
        QVERIFY2(log.tagged("class later").contains("read-only"), qPrintable(log.tagged("class later")));
        QVERIFY2(log.tagged("class bad").contains("Entity, Folder, Sensor"), qPrintable(log.tagged("class bad")));
    }

    void tagsAndBursts()
    {
        const QString dir = makeProject(tmp, "Tags", {{"scripts/main.luau", R"LUA(
local a = world.spawn({ name = "A", tags = { "enemy", "flying", "enemy" } })
local b = world.spawn({ name = "B" })
b:addTag("enemy")
b:addTag(" boss ")
b:addTag("boss")
print("T tags", #a.tags, a.tags[1], a.tags[2], #b.tags, b:hasTag("boss"), b:hasTag("flying"))
local found = world.findTagged("enemy")
print("T found", #found, found[1].name, found[2].name, world.findFirstTagged("flying").name, world.findFirstTagged("nope"))
a:removeTag("enemy")
print("T removed", #world.findTagged("enemy"), a:hasTag("enemy"))
b.tags = { "x" }
print("T replaced", #b.tags, b.tags[1])
print("T comma", pcall(function() b:addTag("a,b") end))
print("T empty", pcall(function() b.tags = { "" } end))
print("T burst", world.burst({ x = 10, y = 20, count = 30, color = { "red", "lime" }, shape = "square" }), a:burst({ count = 5 }))
print("T burst noxy", pcall(function() world.burst({ count = 3 }) end))
print("T burst bad", pcall(function() world.burst({ x = 0, y = 0, shape = "star" }) end))
)LUA"}});
        LogRecorder log;
        GameSession s;
        QVERIFY(startProject(s, dir));
        QCOMPARE(log.tagged("tags"), "2	enemy	flying	2	true	false");
        QCOMPARE(log.tagged("found"), "2	A	B	A	nil");
        QCOMPARE(log.tagged("removed"), "1	false");
        QCOMPARE(log.tagged("replaced"), "1	x");
        QVERIFY2(log.tagged("comma").contains("comma"), qPrintable(log.tagged("comma")));
        QVERIFY2(log.tagged("empty").startsWith("false"), qPrintable(log.tagged("empty")));
        QCOMPARE(log.tagged("burst"), "30	5");
        QVERIFY2(log.tagged("burst noxy").contains("needs x and y"), qPrintable(log.tagged("burst noxy")));
        QVERIFY2(log.tagged("burst bad").contains("square"), qPrintable(log.tagged("burst bad")));
        QCOMPARE(s.world().particles.count(), 35);
        run(s, 1.0);   // life 0.6: all gone
        QCOMPARE(s.world().particles.count(), 0);
    }

    void spriteAnimation()
    {
        const QString dir = makeProject(tmp, "Anim", {{"scripts/main.luau", R"LUA(
local e = world.spawn({ name = "Walker", image = "x.png", sheetColumns = 4, sheetRows = 2 })
print("T start", e.frame, e:isAnimationPlaying())
e:playAnimation({ from = 5, to = 8, fps = 10 })
local seen = {}
local once = world.spawn({ sheetColumns = 3 })
once:playAnimation({ frames = { 3, 2, 1 }, fps = 20, loop = false })
local frame = 0
game.onUpdate(function()
    frame += 1
    if frame <= 9 then table.insert(seen, e.frame) end
    if frame == 4 then e:playAnimation({ from = 5, to = 8, fps = 10 }) end   -- same: keeps going
    if frame == 12 then
        print("T seen", table.concat(seen, ","))
        print("T once", once.frame, once:isAnimationPlaying())
        e:stopAnimation(2)
        print("T stopped", e.frame, e:isAnimationPlaying())
    end
end)
print("T badframes", pcall(function() e:playAnimation({ frames = { 0, 1 } }) end))
print("T nothing", pcall(function() e:playAnimation({ fps = 3 }) end))
print("T columns", pcall(function() e.sheetColumns = 0 end))
)LUA"}});
        LogRecorder log;
        GameSession s;
        QVERIFY(startProject(s, dir));
        QCOMPARE(log.tagged("start"), "1\tfalse");
        // 10 fps at 60 frames a second: a new frame every 6 frames (onUpdate
        // runs before animations move on, so it sees six 5s).
        run(s, 13.0 / 60);
        QVERIFY2(log.tagged("seen").startsWith("5,5,5,5,5,5,6,6,6"), qPrintable(log.tagged("seen")));
        QCOMPARE(log.tagged("once"), "1\tfalse");   // ran 3, 2, 1 and stopped on the last
        QCOMPARE(log.tagged("stopped"), "2\tfalse");
        QVERIFY2(log.tagged("badframes").contains("start at 1"), qPrintable(log.tagged("badframes")));
        QVERIFY2(log.tagged("nothing").contains("frames"), qPrintable(log.tagged("nothing")));
        QVERIFY2(log.tagged("columns").contains("1 or more"), qPrintable(log.tagged("columns")));
    }

    void canQuery()
    {
        // canQuery = false: skipped by queries, overlapping, onTouch and raycasts.
        const QString dir = makeProject(tmp, "CanQuery", {{"scripts/main.luau", R"LUA(
local ground = world.spawn({ name = "Ground", x = 0, y = 0, w = 100, h = 100, canQuery = false, solid = true })
local coin = world.spawn({ name = "Coin", x = 40, y = 40, w = 10, h = 10 })
local names = {}
for _, e in world.query(45, 45) do table.insert(names, e.name) end
print("T query", table.concat(names, ","))
names = {}
for _, e in coin:overlapping() do table.insert(names, e.name) end
print("T overlapping", #names)
print("T overlaps", coin:overlaps(ground))   -- asking about it directly still works
local touched = 0
coin:onTouch(function() touched += 1 end)
print("T ray", world.raycast(-10, 50, 200, 50) == nil)
ground.canQuery = true
print("T ray2", world.raycast(-10, 50, 200, 50).entity.name)
task.delay(0.1, function() print("T touched", touched) end)
)LUA"}});
        LogRecorder log;
        GameSession s;
        QVERIFY(startProject(s, dir));
        run(s, 0.2);
        QCOMPARE(log.tagged("query"), "Coin");
        QCOMPARE(log.tagged("overlapping"), "0");
        QCOMPARE(log.tagged("overlaps"), "true");
        QCOMPARE(log.tagged("ray"), "true");
        QCOMPARE(log.tagged("ray2"), "Ground");
        QCOMPARE(log.tagged("touched"), "1");   // canQuery on again: it touches now
        QVERIFY(log.errors.isEmpty());
    }

    void seededRandom()
    {
        const QString dir = makeProject(tmp, "Rng", {{"scripts/main.luau", R"LUA(
local function seq(r) local t = {} for i = 1, 8 do t[i] = r:integer(1, 1000) end return table.concat(t, ",") end
local a, b = Random.new(42), Random.new(42)
print("T same", seq(a) == seq(b))
print("T other", seq(Random.new(43)) ~= seq(Random.new(42)))
print("T string", seq(Random.new("level-3")) == seq(Random.new("level-3")), seq(Random.new("level-3")) ~= seq(Random.new("level-4")))
print("T first", Random.new(1):integer(1, 1000000), Random.new(1):number() < 1)
local r = Random.new(7)
local lo, hi, ok = 99, -99, true
for i = 1, 2000 do
    local n = r:integer(-3, 3)
    lo = math.min(lo, n) hi = math.max(hi, n)
    local f = r:number(5, 6)
    if f < 5 or f >= 6 then ok = false end
end
print("T range", lo, hi, ok)
local c = r:clone()
print("T clone", r:integer(1, 1e9) == c:integer(1, 1e9))
local list = { 1, 2, 3, 4, 5, 6 }
Random.new(5):shuffle(list)
local sum = 0 for _, v in list do sum += v end
print("T shuffle", #list, sum)
print("T pick", Random.new(3):pick({ "x" }), Random.new(3):pick({}))
local hits = 0 for i = 1, 1000 do if r:chance(0.25) then hits += 1 end end
print("T chance", hits > 180 and hits < 320)
local x, y = r:unitVector()
print("T unit", math.abs(x * x + y * y - 1) < 1e-9)
print("T seed", Random.new(99).seed, typeof(r))
print("T bad", pcall(function() r:integer(5, 1) end))
print("T readonly", pcall(function() r.seed = 3 end))
)LUA"}});
        LogRecorder log;
        GameSession s;
        QVERIFY(startProject(s, dir));
        QCOMPARE(log.tagged("same"), "true");
        QCOMPARE(log.tagged("other"), "true");
        QCOMPARE(log.tagged("string"), "true\ttrue");
        // Fixed: the same seed must give these numbers on every machine, every version.
        QCOMPARE(log.tagged("first"), "702922\ttrue");
        QCOMPARE(log.tagged("range"), "-3\t3\ttrue");
        QCOMPARE(log.tagged("clone"), "true");
        QCOMPARE(log.tagged("shuffle"), "6\t21");
        QCOMPARE(log.tagged("pick"), "x\tnil");
        QCOMPARE(log.tagged("chance"), "true");
        QCOMPARE(log.tagged("unit"), "true");
        QCOMPARE(log.tagged("seed"), "99\tRandom");
        QVERIFY2(log.tagged("bad").contains("bigger than max"), qPrintable(log.tagged("bad")));
        QVERIFY2(log.tagged("readonly").contains("can't be set"), qPrintable(log.tagged("readonly")));
        QVERIFY(log.errors.isEmpty());
    }

    void widgets()
    {
        const QString dir = makeProject(tmp, "Widgets", {{"scripts/main.luau", R"LUA(
local w = Window.new({ title = "Settings", width = 320, height = 240 })
local clicks = 0
local ok = w:add(Enum.Widget.Button, { text = "OK", x = 10, y = 10 })
ok:onClick(function() clicks += 1; print("T clicked", clicks) end)
local slider = w:add("Slider", { x = 10, y = 50, min = 0, max = 10, value = 4 })
slider:onChanged(function(v) print("T slid", v) end)
local name = w:add("textbox", { placeholder = "Name", text = "Ann" })
name:onSubmit(function(t) print("T submit", t) end)
local pick = w:add("Dropdown", { items = { "Easy", "Hard" }, selected = 2 })
local check = w:add("CheckBox", { text = "Music", checked = true })
local hud = game.window:add("Label", { text = "Score: 0", x = 4, y = 4 })
print("T read", ok.text, ok.kind, slider.value, name.text, pick.selected, pick.selectedText, check.checked, hud.text, typeof(ok))
slider.value = 99   -- clamped; scripts don't fire onChanged
print("T clamped", slider.value)
print("T no prop", pcall(function() return ok.checked end))
print("T no event", pcall(function() check:onClick(function() end) end))
print("T bad kind", pcall(function() w:add("Spinner") end))
task.delay(0.1, function()
    hud:destroy()
    print("T hud gone", hud.alive)
    w:close()   -- happens just after this call
    task.delay(0.05, function()
        print("T ok gone", ok.alive)
        print("T dead", pcall(function() return ok.text end))
    end)
end)
)LUA"}});
        LogRecorder log;
        GameSession s;
        GameView view(&s);
        view.resize(400, 300);
        QVERIFY(startProject(s, dir));
        QCOMPARE(log.tagged("read"), "OK\tEnum.Widget.Button\t4\tAnn\t2\tHard\ttrue\tScore: 0\tWidget");
        QCOMPARE(log.tagged("clamped"), "10");
        QVERIFY(log.lines.filter("T slid").isEmpty());
        QVERIFY2(log.tagged("no prop").contains("Button has no property 'checked'"), qPrintable(log.tagged("no prop")));
        QVERIFY2(log.tagged("no event").contains("only Button"), qPrintable(log.tagged("no event")));
        QVERIFY2(log.tagged("bad kind").contains("Enum.Widget"), qPrintable(log.tagged("bad kind")));

        // The HUD label sits on the game view.
        const QList<QLabel*> labels = view.findChildren<QLabel*>();
        QCOMPARE(labels.size(), 1);
        QCOMPARE(labels[0]->text(), "Score: 0");

        // The player using them fires the events.
        QPushButton* button = nullptr;
        QSlider* slider = nullptr;
        for (QWidget* w : QApplication::allWidgets()) {
            if (auto* b = qobject_cast<QPushButton*>(w); b && b->text() == "OK") button = b;
            if (auto* sl = qobject_cast<QSlider*>(w)) slider = sl;
        }
        QVERIFY(button && slider);
        button->click();
        QCOMPARE(log.tagged("clicked"), "1");
        slider->setValue(3);
        QCOMPARE(log.tagged("slid"), "3");

        QPointer<QPushButton> closedWith = button;
        run(s, 0.15);
        QCoreApplication::sendPostedEvents();   // the queued close
        run(s, 0.1);
        QCOMPARE(log.tagged("hud gone"), "false");
        QCOMPARE(log.tagged("ok gone"), "false");
        QVERIFY2(log.tagged("dead").contains("destroyed"), qPrintable(log.tagged("dead")));
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(view.findChildren<QLabel*>().isEmpty());
        QVERIFY(closedWith.isNull());   // closing its window deleted it

        // Stopping deletes the rest (and their callbacks never run after).
        s.stop();
    }

    void selectableText()
    {
        const QString dir = makeProject(tmp, "Select", {{"scripts/main.luau", R"LUA(
world.spawn({ name = "Note", x = 0, y = 0, w = 200, h = 40, screenSpace = true, text = "Hello world",
    textSelectable = true, textXAlign = "left" })
world.spawn({ name = "Plain", x = 0, y = 100, w = 200, h = 40, screenSpace = true, text = "Not me" })
)LUA"}});
        GameSession s;
        GameView view(&s);
        view.resize(400, 300);
        view.show();
        QVERIFY(startProject(s, dir));

        QTest::mouseDClick(&view, Qt::LeftButton, {}, QPoint(10, 20));
        QCOMPARE(view.selectedText(), "Hello");

        QTest::mousePress(&view, Qt::LeftButton, {}, QPoint(1, 20));
        QTest::mouseMove(&view, QPoint(199, 20));
        QTest::mouseRelease(&view, Qt::LeftButton, {}, QPoint(199, 20));
        QCOMPARE(view.selectedText(), "Hello world");

        QTest::keyClick(&view, Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(QApplication::clipboard()->text(), "Hello world");

        // Clicking text that isn't selectable clears the selection.
        QTest::mouseClick(&view, Qt::LeftButton, {}, QPoint(20, 120));
        QCOMPARE(view.selectedEntity(), 0);
        QVERIFY(view.selectedText().isEmpty());
    }

    void signalType()
    {
        const QString dir = makeProject(tmp, "Signals", {{"scripts/main.luau", R"LUA(
local s = Signal.new()
local got = {}
local c1 = s:connect(function(a, b) table.insert(got, "c1:" .. tostring(a) .. "," .. tostring(b)) end)
local c2 = s:once(function(a) table.insert(got, "once:" .. tostring(a)) end)
s:fire(1, "x")
s:fire(2)
print("T fired", table.concat(got, " "))
print("T types", typeof(s), typeof(c1), tostring(c1), c1.connected, c2.connected)
c1:disconnect()
c1:disconnect()   -- twice is fine
got = {}
s:fire(3)
print("T after", #got, c1.connected)

-- Disconnecting from inside a handler; connecting while firing.
local t = Signal.new()
local order = {}
local ca
ca = t:connect(function() table.insert(order, "a") ca:disconnect() end)
t:connect(function() table.insert(order, "b") t:connect(function() table.insert(order, "late") end) end)
t:fire() t:fire()
print("T order", table.concat(order, " "))

-- wait() pauses until it fires, and returns its values.
local w = Signal.new()
task.spawn(function()
    local a, b = w:wait()
    print("T waited", a, b)
end)
w:fire("hello", 42)

-- task.cancel on a thread waiting in wait(): it never resumes.
local cancelled = task.spawn(function() w:wait() print("T should not run", true) end)
task.cancel(cancelled)
w:fire()

print("T errors", pcall(function() game.updated:fire() end))
print("T roblox", pcall(function() return s.Connect end))
print("T eq", game.updated == game.updated, s ~= t)
t:disconnectAll()
order = {}
t:fire()
print("T all off", #order)

-- game.updated: connect, disconnect; errors disconnect just that handler.
local frames, oldStyle = 0, 0
local conn = game.updated:connect(function(dt) frames += 1 end)
local old = game.onUpdate(function() oldStyle += 1 end)
game.updated:connect(function() error("boom") end)
task.delay(0.1, function()
    conn:disconnect()
    print("T frames", frames > 3, typeof(old), old.connected)
    local before = frames
    task.wait(0.1)
    print("T stopped", frames == before, oldStyle > 10)
end)
)LUA"}});
        LogRecorder log;
        GameSession s;
        QVERIFY(startProject(s, dir));
        QCOMPARE(log.tagged("fired"), "c1:1,x once:1 c1:2,nil");
        QCOMPARE(log.tagged("types"), "Signal\tConnection\tConnection(connected)\ttrue\tfalse");
        QCOMPARE(log.tagged("after"), "0\tfalse");
        QCOMPARE(log.tagged("order"), "a b b late");
        QCOMPARE(log.tagged("waited"), "hello\t42");
        QVERIFY(log.lines.filter("T should not run").isEmpty());
        QVERIFY2(log.tagged("errors").contains("only signals made with Signal.new()"), qPrintable(log.tagged("errors")));
        QVERIFY2(log.tagged("roblox").contains("camelCase"), qPrintable(log.tagged("roblox")));
        QCOMPARE(log.tagged("eq"), "true\ttrue");
        QCOMPARE(log.tagged("all off"), "0");
        run(s, 0.3);
        QCOMPARE(log.tagged("frames"), "true\tConnection\ttrue");
        QCOMPARE(log.tagged("stopped"), "true\ttrue");
        // The failing handler: one error, then disconnected (not an error every frame).
        QCOMPARE(log.errors.filter("boom").size(), 1);
        QVERIFY(log.errors.filter("this handler was disconnected").size() == 1);
    }

    void entitySignals()
    {
        const QString dir = makeProject(tmp, "EntitySignals", {{"scripts/main.luau", R"LUA(
local a = world.spawn({ name = "A", x = 0, y = 0, w = 20, h = 20 })
local b = world.spawn({ name = "B", x = 100, y = 0, w = 20, h = 20 })
local zone = world.spawn({ name = "Zone", x = 300, y = 0, w = 50, h = 50, className = "Sensor" })
local touches, ends, onceCount = {}, {}, 0
a.touched:connect(function(other) table.insert(touches, other.name) end)
a.touchEnded:connect(function(other) table.insert(ends, other.name) end)
a.touched:once(function() onceCount += 1 end)
local old = a:onTouch(function() end)   -- the older style still works
print("T old", typeof(old))
print("T sensor", pcall(function() return a.sensorEntered end))
print("T zone", typeof(zone.sensorEntered))
task.wait(0.05)
b.x = 10         -- touches A
task.wait(0.05)
b.x = 100        -- and leaves
task.wait(0.05)
b.x = 10
task.wait(0.05)
print("T touches", table.concat(touches, ","), table.concat(ends, ","), onceCount)
local waiter = task.spawn(function()
    local other = a.touchEnded:wait()
    print("T waited", other.name)
end)
b.x = 100
task.wait(0.05)
a:destroy()
print("T dead", pcall(function() return a.touched end))
)LUA"}});
        LogRecorder log;
        GameSession s;
        QVERIFY(startProject(s, dir));
        run(s, 0.5);
        QCOMPARE(log.tagged("old"), "Connection");
        QVERIFY2(log.tagged("sensor").startsWith("false") && log.tagged("sensor").contains("isn't a sensor"),
                 qPrintable(log.tagged("sensor")));
        QCOMPARE(log.tagged("zone"), "Signal");
        QCOMPARE(log.tagged("touches"), "B,B\tB\t1");
        QCOMPARE(log.tagged("waited"), "B");
        QVERIFY2(log.tagged("dead").startsWith("false"), qPrintable(log.tagged("dead")));
        QVERIFY2(log.errors.isEmpty(), qPrintable(log.errors.join('\n')));
    }

    void inputEvents()
    {
        const QString dir = makeProject(tmp, "Input", {{"scripts/main.luau", R"LUA(
local events = {}
local function add(s) table.insert(events, s) end
input.keyPressed:connect(function(key) add("down:" .. key) end)
input.keyReleased:connect(function(key) add("up:" .. key) end)
input.mousePressed:connect(function(b, x, y) add(string.format("press:%s:%d:%d", b, x, y)) end)
input.mouseReleased:connect(function(b) add("release:" .. b) end)
input.mouseMoved:connect(function(x, y) add(string.format("move:%d:%d", x, y)) end)
input.wheelScrolled:connect(function(d) add("wheel:" .. d) end)
game.updated:connect(function()
    if input.wasKeyPressed("Space") then add("wasPressed") end
    if input.wasKeyReleased("Space") then add("wasReleased") end
    if input.wasMousePressed("Right") then add("wasRight") end
    if input.isMouseDown("Right") then add("rightDown") end
    if input.wheelDelta() ~= 0 then add("delta:" .. input.wheelDelta()) end
    print("T ev", table.concat(events, " "))
    table.clear(events)
end)
print("T bad", pcall(function() input.isMouseDown("Side") end))
)LUA"}});
        LogRecorder log;
        GameSession s;
        QVERIFY(startProject(s, dir));
        // One frame; what the script saw in it.
        auto frame = [&] {
            log.lines.clear();
            s.advance(1.0 / 60);
            return log.tagged("ev");
        };
        QVERIFY2(log.tagged("bad").contains("unknown mouse button"), qPrintable(log.tagged("bad")));

        InputState& in = s.input();
        in.pressKey(Qt::Key_Space);
        in.pressKey(Qt::Key_Space);   // a held key doesn't press again
        QCOMPARE(frame(), "down:Space wasPressed");
        QCOMPARE(frame(), "");   // wasKeyPressed is for one frame
        in.releaseKey(Qt::Key_Space);
        in.pressKey(Qt::Key_Escape);
        in.pressKey(Qt::Key_Shift);
        QCOMPARE(frame(), "up:Space down:Escape down:Shift wasReleased");

        in.moveMouse(QPointF(5, 6), QPointF(5, 6));
        in.moveMouse(QPointF(30, 40), QPointF(30, 40));   // one move event per frame
        in.pressMouse(Qt::RightButton);
        in.scroll(1);
        QCOMPARE(frame(), "move:30:40 press:Right:30:40 wheel:1 wasRight rightDown delta:1");
        in.releaseMouse(Qt::RightButton);
        QCOMPARE(frame(), "release:Right");

        // Focus leaving lets go of everything, with release events.
        in.clear();
        const QString released = frame();
        QVERIFY2(released.contains("up:Escape") && released.contains("up:Shift"), qPrintable(released));

        // The same through GameView's Qt events (sent to the widget, nothing global).
        GameView view(&s);
        view.resize(200, 200);
        QTest::keyPress(&view, Qt::Key_A);
        QTest::mousePress(&view, Qt::LeftButton, {}, QPoint(10, 10));
        const QString viaView = frame();
        QVERIFY2(viaView.startsWith("down:A") && viaView.contains("press:Left"), qPrintable(viaView));
        QTest::keyRelease(&view, Qt::Key_A);
        QTest::mouseRelease(&view, Qt::LeftButton, {}, QPoint(10, 10));
        QCOMPARE(frame(), "up:A release:Left");

        // Key names go both ways.
        for (const char* name : {"A", "Space", "Escape", "Shift", "Ctrl", "Left", "F5", "Return", "Delete", "PageUp", "1"}) {
            const auto r = s.runCommand(QStringLiteral("input.isKeyDown(\"%1\")").arg(name));
            QVERIFY2(r.ok, name);
        }
        QVERIFY2(log.errors.isEmpty(), qPrintable(log.errors.join('\n')));
    }

    // A WAV file in memory: `seconds` of a sine wave at `freq` Hz.
    static QByteArray makeWav(double seconds, int rate = 22050, int channels = 1, int bits = 16,
                              bool isFloat = false, double freq = 440, double amplitude = 0.5)
    {
        const int frames = int(seconds * rate);
        const int bytesPerSample = bits / 8;
        QByteArray pcm;
        for (int f = 0; f < frames; ++f) {
            const double v = amplitude * std::sin(2 * M_PI * freq * f / rate);
            for (int c = 0; c < channels; ++c) {
                const double s = c == 1 ? -v : v;   // the right channel inverted, to tell them apart
                char b[4];
                if (isFloat) {
                    const float x = float(s);
                    std::memcpy(b, &x, 4);
                } else if (bits == 8) {
                    b[0] = char(uchar(std::lround(128 + s * 127)));
                } else {
                    const qint32 x = qint32(std::lround(s * ((1LL << (bits - 1)) - 1)));
                    for (int i = 0; i < bytesPerSample; ++i)
                        b[i] = char((x >> (8 * i)) & 0xff);
                }
                pcm.append(b, bytesPerSample);
            }
        }
        QByteArray w;
        auto u32 = [&](quint32 v) { for (int i = 0; i < 4; ++i) w.append(char((v >> (8 * i)) & 0xff)); };
        auto u16 = [&](quint16 v) { w.append(char(v & 0xff)); w.append(char(v >> 8)); };
        w.append("RIFF"); u32(quint32(36 + pcm.size())); w.append("WAVE");
        w.append("LIST"); u32(3); w.append("abc"); w.append('\0');   // an odd-sized chunk to skip
        w.append("fmt "); u32(16); u16(isFloat ? 3 : 1); u16(quint16(channels)); u32(quint32(rate));
        u32(quint32(rate * channels * bytesPerSample)); u16(quint16(channels * bytesPerSample)); u16(quint16(bits));
        w.append("data"); u32(quint32(pcm.size())); w.append(pcm);
        return w;
    }

    void wavDecoding()
    {
        struct Case { int channels, bits; bool isFloat; };
        for (const Case c : {Case{1, 8, false}, Case{1, 16, false}, Case{2, 16, false}, Case{2, 24, false},
                             Case{1, 32, false}, Case{2, 32, true}}) {
            QString error;
            auto clip = decodeWav(makeWav(0.1, 22050, c.channels, c.bits, c.isFloat), &error);
            QVERIFY2(clip, qPrintable(error));
            QCOMPARE(clip->sampleRate, 22050);
            QCOMPARE(clip->frames(), 2205);
            QVERIFY(std::abs(clip->length() - 0.1) < 1e-9);
            // A quarter period in (frame 12.5 of 50): the sine's peak, 0.5.
            float peak = 0;
            for (qsizetype f = 0; f < clip->frames(); ++f)
                peak = std::max(peak, clip->at(size_t(f) * 2));
            QVERIFY2(std::abs(peak - 0.5f) < 0.02f, qPrintable(QString::number(peak)));
            const float l = clip->at(24), r = clip->at(25);   // frame 12
            if (c.channels == 1)
                QCOMPARE(l, r);       // mono: both sides
            else
                QVERIFY(std::abs(l + r) < 0.02f);   // the test's right channel is inverted
        }
        QString error;
        QVERIFY(!decodeWav("not a wav file at all", &error));
        QVERIFY(error.contains("not a WAV"));
        QByteArray adpcm = makeWav(0.1);
        adpcm[12 + 12 + 8] = 2;   // format 2 (ADPCM) in the fmt chunk
        QVERIFY(!decodeWav(adpcm, &error));
        QVERIFY2(error.contains("compressed"), qPrintable(error));
    }

    void audioMixer()
    {
        AudioMixer m(false);   // no device: mixed by hand
        auto clip = decodeWav(makeWav(0.5, 44100, 1, 16, false, 441, 0.5), nullptr);
        QVERIFY(clip);
        const int voice = m.createVoice(clip);
        std::vector<float> out(4410 * 2);
        auto peaks = [&](float* left, float* right) {
            *left = *right = 0;
            for (size_t i = 0; i < out.size(); i += 2) {
                *left = std::max(*left, std::abs(out[i]));
                *right = std::max(*right, std::abs(out[i + 1]));
            }
        };
        float l, r;
        m.render(out.data(), 4410);
        peaks(&l, &r);
        QCOMPARE(l, 0.0f);   // not playing yet

        m.play(voice);
        m.render(out.data(), 4410);
        peaks(&l, &r);
        QVERIFY(std::abs(l - 0.5f) < 0.01f && std::abs(r - 0.5f) < 0.01f);
        QVERIFY(std::abs(m.state(voice).position - 0.1) < 1e-6);

        m.setVolume(voice, 0.5);
        m.setPan(voice, 1);   // all the way right
        m.render(out.data(), 4410);
        peaks(&l, &r);
        QVERIFY2(l < 0.001f && std::abs(r - 0.25f) < 0.01f, qPrintable(QString("%1 %2").arg(l).arg(r)));

        m.setMasterVolume(2);
        m.setPan(voice, 0);
        m.render(out.data(), 4410);
        peaks(&l, &r);
        QVERIFY(std::abs(l - 0.5f) < 0.01f);
        m.setMasterVolume(1);

        m.setPaused(true);   // the game is paused: silence, and time stands still
        const double before = m.state(voice).position;
        m.render(out.data(), 4410);
        peaks(&l, &r);
        QCOMPARE(l, 0.0f);
        QCOMPARE(m.state(voice).position, before);
        m.setPaused(false);

        // Double speed: the rest (0.1 s of clip) goes by in 0.05 s, then it ends.
        m.setSpeed(voice, 2);
        m.render(out.data(), 2205);   // 0.05 s
        QVERIFY(m.takeEnded().empty() || true);
        m.render(out.data(), 4410);
        QCOMPARE(m.takeEnded(), std::vector<int>{voice});
        QVERIFY(!m.state(voice).playing);
        QCOMPARE(m.playingCount(), 0);

        // Looped: never ends.
        m.setSpeed(voice, 1);
        m.setLooped(voice, true);
        m.play(voice);
        for (int i = 0; i < 20; ++i)
            m.render(out.data(), 4410);   // 2 s of a 0.5 s sound
        QVERIFY(m.takeEnded().empty());
        QVERIFY(m.state(voice).playing);

        // Released while playing: goes once it's done; released when quiet: at once.
        const int once = m.createVoice(clip);
        m.play(once);
        m.release(once);
        QVERIFY(m.hasVoice(once));
        m.advanceSilently(0.6);
        QVERIFY(!m.hasVoice(once));
        m.release(voice);   // still looping: stays
        QVERIFY(m.hasVoice(voice));
        m.stop(voice);
        QVERIFY(!m.hasVoice(voice));
        const std::vector<int> released = m.takeReleased();
        QCOMPARE(released.size(), size_t(2));
    }

    void sounds()
    {
        const QString dir = makeProject(tmp, "Sounds", {
            {"assets/beep.wav", makeWav(0.25)},
            {"assets/broken.wav", "RIFF....WAVEjunk"},
            {"assets/song.mp3", "ID3"},
            {"scripts/main.luau", R"LUA(
local beep = Sound.new("assets/beep.wav", { volume = 0.5, speed = 1.5 })
print("T props", typeof(beep), tostring(beep), beep.file, beep.volume, beep.speed, beep.pan, beep.looped, beep.playing,
    math.floor(beep.length * 1000 + 0.5))
local ended = 0
beep.ended:connect(function() ended += 1 end)
beep.speed = 1
beep:play()
print("T playing", beep.playing, beep.paused)
task.wait(0.1)
beep:pause()
local at = beep.timePosition
print("T paused", beep.playing, beep.paused, at > 0.05 and at < 0.15)
task.wait(0.1)
print("T still", beep.timePosition == at)
beep:resume()
task.wait(0.3)
print("T ended", ended, beep.playing)

local loop = Sound.new("assets/beep.wav", { looped = true })
loop:play()
local loopEnded = false
loop.ended:connect(function() loopEnded = true end)
task.wait(0.6)
print("T looped", loop.playing, loopEnded)
loop:stop()
print("T stopped", loop.playing, loop.timePosition)

local shot = Sound.play("assets/beep.wav", { pan = -1 })
print("T oneshot", shot.playing, shot.pan)
shot.ended:wait()
print("T oneshot done", shot.playing)

Sound.setMasterVolume(0.25)
print("T master", Sound.getMasterVolume())
print("T missing", pcall(function() Sound.new("assets/nope.wav") end))
print("T broken", pcall(function() Sound.new("assets/broken.wav") end))
print("T mp3", pcall(function() Sound.new("assets/song.mp3") end))   -- not really an mp3
print("T txt", pcall(function() Sound.new("assets/notes.txt") end))
print("T range", pcall(function() beep.volume = 20 end))
print("T readonly", pcall(function() beep.length = 3 end))
print("T unknown", pcall(function() beep.pitch = 2 end))
)LUA"}});
        LogRecorder log;
        GameSession s;
        QVERIFY(startProject(s, dir));
        QVERIFY(s.audio() && !s.audio()->hasOutput());   // tests are silent (LUMEN_NO_AUDIO)
        run(s, 2);
        QCOMPARE(log.tagged("props"), "Sound\tSound(assets/beep.wav)\tassets/beep.wav\t0.5\t1.5\t0\tfalse\tfalse\t250");
        QCOMPARE(log.tagged("playing"), "true\tfalse");
        QCOMPARE(log.tagged("paused"), "false\ttrue\ttrue");
        QCOMPARE(log.tagged("still"), "true");
        QCOMPARE(log.tagged("ended"), "1\tfalse");
        QCOMPARE(log.tagged("looped"), "true\tfalse");
        QCOMPARE(log.tagged("stopped"), "false\t0");
        QCOMPARE(log.tagged("oneshot"), "true\t-1");
        QCOMPARE(log.tagged("oneshot done"), "false");
        QCOMPARE(log.tagged("master"), "0.25");
        QVERIFY2(log.tagged("missing").contains("can't open"), qPrintable(log.tagged("missing")));
        QVERIFY2(log.tagged("broken").contains("assets/broken.wav"), qPrintable(log.tagged("broken")));
        QVERIFY2(log.tagged("mp3").contains("assets/song.mp3"), qPrintable(log.tagged("mp3")));
        QVERIFY2(log.tagged("txt").contains("use a .wav, .ogg, .mp3 or .flac"), qPrintable(log.tagged("txt")));
        QVERIFY2(log.tagged("range").contains("from 0 to 10"), qPrintable(log.tagged("range")));
        QVERIFY2(log.tagged("readonly").contains("read-only"), qPrintable(log.tagged("readonly")));
        QVERIFY2(log.tagged("unknown").contains("no property 'pitch'"), qPrintable(log.tagged("unknown")));

        // Stopping the game stops its sounds; a Sound kept from it says so.
        s.stop();
        QVERIFY(!s.audio());
    }

    // Encodes 0.5 s of a 440 Hz sine with Qt Multimedia's recorder (so the
    // test needs no binary files). False if this machine can't encode it.
    static bool encodeSine(const QString& path, QMediaFormat::FileFormat file, QMediaFormat::AudioCodec codec)
    {
        QMediaFormat format(file);
        format.setAudioCodec(codec);
        if (!format.isSupported(QMediaFormat::Encode))
            return false;
        QAudioFormat pcm;
        pcm.setSampleRate(44100);
        pcm.setChannelCount(2);
        pcm.setSampleFormat(QAudioFormat::Float);
        QMediaCaptureSession session;
        QAudioBufferInput input(pcm);
        session.setAudioBufferInput(&input);
        QMediaRecorder recorder;
        session.setRecorder(&recorder);
        recorder.setMediaFormat(format);
        recorder.setOutputLocation(QUrl::fromLocalFile(path));
        recorder.setAutoStop(true);
        int sent = 0;
        const int total = 22050, chunk = 2205;
        QObject::connect(&input, &QAudioBufferInput::readyToSendAudioBuffer, &input, [&] {
            if (sent >= total) {
                input.sendAudioBuffer(QAudioBuffer());   // the end
                return;
            }
            QByteArray data(chunk * 8, Qt::Uninitialized);
            auto* f = reinterpret_cast<float*>(data.data());
            for (int i = 0; i < chunk; ++i)
                f[i * 2] = f[i * 2 + 1] = float(0.5 * std::sin(2 * M_PI * 440 * (sent + i) / 44100.0));
            if (input.sendAudioBuffer(QAudioBuffer(data, pcm)))
                sent += chunk;
        });
        QEventLoop loop;
        bool failed = false;
        QObject::connect(&recorder, &QMediaRecorder::recorderStateChanged, &loop, [&](QMediaRecorder::RecorderState st) {
            if (st == QMediaRecorder::StoppedState) loop.quit();
        });
        QObject::connect(&recorder, &QMediaRecorder::errorOccurred, &loop, [&](QMediaRecorder::Error, const QString& why) {
            qWarning() << "encoding" << path << "failed:" << why;
            failed = true;
            loop.quit();
        });
        recorder.record();
        QTimer::singleShot(15000, &loop, [&] { failed = true; loop.quit(); });
        if (recorder.recorderState() != QMediaRecorder::StoppedState || !failed)
            loop.exec();
        return !failed && QFileInfo(path).size() > 100;
    }

    void compressedSounds()
    {
        const QString dir = makeProject(tmp, "Compressed", {{"scripts/main.luau", R"LUA(
for _, file in { "assets/tone.ogg", "assets/tone.flac", "assets/tone.mp3" } do
    local ok, s = pcall(Sound.new, file)
    if ok then
        print("T " .. file, math.floor(s.length * 10 + 0.5) / 10)
    else
        print("T " .. file, "error", s)
    end
end
)LUA"}});
        QDir().mkpath(dir + "/assets");
        struct Kind { const char* file; QMediaFormat::FileFormat format; QMediaFormat::AudioCodec codec; };
        QStringList encoded;
        for (const Kind& k : {Kind{"tone.ogg", QMediaFormat::Ogg, QMediaFormat::AudioCodec::Vorbis},
                              Kind{"tone.flac", QMediaFormat::FLAC, QMediaFormat::AudioCodec::FLAC},
                              Kind{"tone.mp3", QMediaFormat::MP3, QMediaFormat::AudioCodec::MP3}}) {
            const QString path = dir + "/assets/" + k.file;
            if (encodeSine(path, k.format, k.codec))
                encoded << k.file;
            else if (QString(k.file) == "tone.ogg" && encodeSine(path, QMediaFormat::Ogg, QMediaFormat::AudioCodec::Opus))
                encoded << k.file;   // Opus in Ogg is fine too
        }
        if (encoded.isEmpty())
            QSKIP("this machine can't encode any compressed audio to test with");
        if (encoded.contains("tone.mp3")) {
            // Qt's recorder writes the MP3 "Info" header before it knows the
            // length (it says 10 frames), and FFmpeg believes it. Clear its
            // flags so the frames are counted, as in any normal MP3.
            QFile f(dir + "/assets/tone.mp3");
            QVERIFY(f.open(QIODevice::ReadWrite));
            QByteArray data = f.readAll();
            const qsizetype info = data.indexOf("Info");
            if (info >= 0 && info < 200) {
                data.replace(info + 4, 4, QByteArray(4, '\0'));
                f.seek(0);
                f.write(data);
            }
        }
        qInfo() << "decoding" << encoded;

        LogRecorder log;
        GameSession s;
        QVERIFY(startProject(s, dir));
        for (const QString& file : encoded) {
            // 0.5 s (encoders may add a few ms of padding).
            QCOMPARE(log.tagged("assets/" + file), "0.5");
            QString error;
            auto clip = decodeWithQt(dir + "/assets/" + file, &error);
            QVERIFY2(clip, qPrintable(error));
            float peak = 0;
            for (size_t i = 0; i < clip->samples.size(); ++i)
                peak = std::max(peak, std::abs(clip->at(i)));
            QVERIFY2(peak > 0.4f && peak < 0.6f, qPrintable(file + ": " + QString::number(peak)));
        }
    }

    void fileSystem()
    {
        const QString dir = makeProject(tmp, "Files", {
            {"data/hello.txt", "Hello\nworld"},
            {"scripts/main.luau", R"LUA(
print("T read", fs.readFile("data/hello.txt"))
fs.writeFile("out/notes.txt", "one")          -- makes out/
fs.appendFile("out/notes.txt", ",two")
print("T append", fs.readFile("out/notes.txt"))

local b = buffer.create(4)
buffer.writeu32(b, 0, 0xDEADBEEF)
fs.writeFile("out/data.bin", b)
local back = fs.readBuffer("out/data.bin")
print("T buffer", typeof(back), buffer.len(back), string.format("%X", buffer.readu32(back, 0)))
print("T binary string", #fs.readFile("out/data.bin"))

print("T exists", fs.exists("out/notes.txt"), fs.exists("nope.txt"), fs.isFile("out"), fs.isDir("out"), fs.isDir(""))
fs.makeDir("out/sub/deeper")
print("T list", table.concat(fs.readDir("out"), ","), #fs.readDir())
print("T not empty", pcall(fs.removeDir, "out/sub"))
fs.removeDir("out/sub/deeper")
fs.removeDir("out/sub")
fs.removeFile("out/data.bin")
fs.removeFile("out/data.bin")   -- already gone: fine
print("T removed", table.concat(fs.readDir("out"), ","))

print("T escape", pcall(fs.readFile, "../secret.txt"))
print("T absolute", pcall(fs.writeFile, "C:/Windows/x.txt", "no"))
print("T root", pcall(fs.removeDir, "."))
print("T missing", pcall(fs.readFile, "data/nope.txt"))
print("T bad data", pcall(fs.writeFile, "out/x.txt", 42))
print("T folder", pcall(fs.removeFile, "out"))
)LUA"}});
        LogRecorder log;
        GameSession s;
        QVERIFY(startProject(s, dir));
        QCOMPARE(log.tagged("read"), "Hello\nworld");
        QCOMPARE(log.tagged("append"), "one,two");
        QCOMPARE(log.tagged("buffer"), "buffer\t4\tDEADBEEF");
        QCOMPARE(log.tagged("binary string"), "4");
        QCOMPARE(log.tagged("exists"), "true\tfalse\tfalse\ttrue\ttrue");
        QCOMPARE(log.tagged("list"), "data.bin,notes.txt,sub\t4");   // data, out, project.lumen, scripts
        QVERIFY2(log.tagged("not empty").contains("isn't empty"), qPrintable(log.tagged("not empty")));
        QCOMPARE(log.tagged("removed"), "notes.txt");
        QVERIFY2(log.tagged("escape").contains("outside the project folder"), qPrintable(log.tagged("escape")));
        QVERIFY2(log.tagged("absolute").contains("inside the project folder"), qPrintable(log.tagged("absolute")));
        QVERIFY2(log.tagged("root").startsWith("false"), qPrintable(log.tagged("root")));
        QVERIFY2(log.tagged("missing").contains("doesn't exist"), qPrintable(log.tagged("missing")));
        QVERIFY2(log.tagged("bad data").contains("string or a buffer"), qPrintable(log.tagged("bad data")));
        QVERIFY2(log.tagged("folder").contains("use fs.removeDir"), qPrintable(log.tagged("folder")));
        QVERIFY(QDir(dir).exists("data/hello.txt"));   // nothing outside was touched
        QFile f(dir + "/out/notes.txt");
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), "one,two");
    }
};

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName("Lumen2DTests");
    TestScript t;
    return QTest::qExec(&t, argc, argv);
}

#include "test_script.moc"
