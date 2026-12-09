// The Luau API as scripts see it: Enum, entity properties, hierarchy and the
// command bar. Each test writes a tiny project, runs it and checks what it
// printed (print("T name", ...)) or asks the running game via runCommand.

#include "TestUtil.h"

#include "core/GameView.h"
#include "core/GameWorld.h"

#include <QApplication>
#include <QClipboard>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QSlider>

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
};

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName("Lumen2DTests");
    TestScript t;
    return QTest::qExec(&t, argc, argv);
}

#include "test_script.moc"
