// The Luau API as scripts see it: Enum, entity properties, hierarchy and the
// command bar. Each test writes a tiny project, runs it and checks what it
// printed (print("T name", ...)) or asks the running game via runCommand.

#include "TestUtil.h"

#include "core/GameWorld.h"

#include <QApplication>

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
};

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName("Lumen2DTests");
    TestScript t;
    return QTest::qExec(&t, argc, argv);
}

#include "test_script.moc"
