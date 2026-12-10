// Physics regressions, each one a bug that was fixed once:
//   - landing on a platform's edge or corner must not sink into it
//   - running over a floor made of tiles must not bump or stall at the seams
// The scripts measure and print; the test checks the numbers.

#include "TestUtil.h"

#include "core/PhysicsWorld.h"

#include <QApplication>

using namespace lumen;
using namespace lumen::test;

class TestPhysics : public QObject
{
    Q_OBJECT
    QTemporaryDir tmp;

private slots:
    void edgeLanding()
    {
        // 231 drops straight down and 231 that clip a platform's corner while
        // moving sideways, at many speeds and heights.
        const QString dir = makeProject(tmp, "Edges", {{"scripts/main.luau", R"LUA(
world.setGravity(0, 1400)
local cases, i = {}, 0
for _, mode in { "vertical", "corner" } do
    for vy = 0, 1000, 50 do
        for h = 10, 70, 6 do
            i += 1
            local px, py = (i % 25) * 400, 200 + math.floor(i / 25) * 300
            local plat = world.spawn({ x = px, y = py, w = 200, h = 20, solid = true })
            local vx = if mode == "corner" then 280 else 0
            local bx = if mode == "corner" then px - 50 else px + 80
            local b = world.spawn({ x = bx, y = py - 40 - h, w = 40, h = 40, physics = true, solid = true,
                lockRotation = true, friction = 0, gravityScale = 2, vx = vx, vy = vy })
            table.insert(cases, { mode = mode, vx = vx, b = b, plat = plat, py = py, maxSink = 0 })
        end
    end
end
game.onUpdate(function()
    for _, c in cases do
        c.b.vx = c.vx
        local sink = c.b.y + c.b.h - c.py
        local onIt = c.b.x + c.b.w > c.plat.x and c.b.x < c.plat.x + c.plat.w
        if onIt and sink > c.maxSink and sink < 25 then c.maxSink = sink end
        if onIt and c.b.onGround and math.abs(sink) < 1 then c.landed = true end
    end
end)
task.delay(0.6, function()
    local stats = {}
    for _, c in cases do
        local s = stats[c.mode] or { n = 0, landed = 0, bad = 0, worst = 0 }
        stats[c.mode] = s
        s.n += 1
        if c.landed then
            s.landed += 1
            if c.maxSink > 0.5 then s.bad += 1 end
            s.worst = math.max(s.worst, c.maxSink)
        end
    end
    for m, s in stats do print(string.format("T %s\tn=%d landed=%d sank=%d worst=%.2f", m, s.n, s.landed, s.bad, s.worst)) end
end)
)LUA"}});
        LogRecorder log;
        GameSession s;
        QVERIFY(startProject(s, dir));
        run(s, 0.7);
        const QString vertical = log.tagged("vertical"), corner = log.tagged("corner");
        qInfo().noquote() << "vertical:" << vertical << " corner:" << corner;
        QCOMPARE(value(vertical, "landed"), 231.0);
        QCOMPARE(value(vertical, "sank"), 0.0);
        QVERIFY2(value(corner, "landed") >= 180, qPrintable(corner));
        // Known: in the real game (uneven frame times) one corner case in 231
        // occasionally sinks ~2.5 px. With fixed frames it shouldn't.
        QVERIFY2(value(corner, "sank") == 0, qPrintable(corner));
    }

    void tileSeams()
    {
        // Runners at 4 speeds, with and without friction, over floors of 32 px tiles.
        const QString dir = makeProject(tmp, "Seams", {{"scripts/main.luau", R"LUA(
world.setGravity(0, 1400)
local runners, lane = {}, 0
for _, speed in { 150, 300, 500, 800 } do
    for _, fr in { 0, 1 } do
        local fy = 200 + lane * 120
        for i = 0, 80 do world.spawn({ x = i * 32, y = fy, w = 32, h = 32, solid = true }) end
        local r = world.spawn({ x = 10, y = fy - 40, w = 40, h = 40, physics = true, solid = true,
            lockRotation = true, friction = fr, gravityScale = 2 })
        table.insert(runners, { r = r, fy = fy, speed = speed, fr = fr, maxBump = 0, stalls = 0 })
        lane += 1
    end
end
local t = 0
game.onUpdate(function(dt)
    t += dt
    for _, c in runners do
        c.r.vx = c.speed
        if t > 0.2 then
            c.maxBump = math.max(c.maxBump, math.abs(c.r.y + 40 - c.fy))
            if c.lastX and c.r.x - c.lastX < c.speed * dt * 0.5 and c.r.x < 2500 then c.stalls += 1 end
        end
        c.lastX = c.r.x
    end
end)
task.delay(2, function()
    for i, c in runners do
        print(string.format("T runner%d\tspeed=%d fr=%d x=%.0f bump=%.2f stalls=%d", i, c.speed, c.fr, c.r.x, c.maxBump, c.stalls))
    end
end)
)LUA"}});
        LogRecorder log;
        GameSession s;
        QVERIFY(startProject(s, dir));
        run(s, 2.1);
        for (int i = 1; i <= 8; ++i) {
            const QString line = log.tagged(QString("runner%1").arg(i));
            QVERIFY2(value(line, "stalls") == 0, qPrintable(line));
            QVERIFY2(value(line, "bump") < 0.5, qPrintable(line));
            // It got about as far as its speed says (a stall would leave it behind).
            QVERIFY2(value(line, "x") > value(line, "speed") * 1.6, qPrintable(line));
        }
    }

    void fallsAndRests()
    {
        const QString dir = makeProject(tmp, "Fall", {{"scripts/main.luau", R"LUA(
world.setGravity(0, 900)
world.spawn({ name = "Floor", x = 0, y = 400, w = 400, h = 20, solid = true })
world.spawn({ name = "Box", x = 100, y = 0, w = 40, h = 40, physics = true, solid = true })
)LUA"}});
        GameSession s;
        QVERIFY(startProject(s, dir));
        run(s, 2.0);
        const Entity* box = s.world().findByName("Box");
        QVERIFY(std::abs(box->y + box->h - 400) < 0.6);
        QVERIFY(box->onGround);
    }

    void circlesAndPolygons()
    {
        // A ball rests on the floor at its radius and rolls down a ramp; a
        // triangle rests on its flat side.
        const QString dir = makeProject(tmp, "Shapes", {{"scripts/main.luau", R"LUA(
world.setGravity(0, 900)
world.spawn({ name = "Floor", x = 0, y = 400, w = 2000, h = 20, solid = true })
world.spawn({ name = "Ball", x = 100, y = 300, w = 40, h = 40, physics = true, solid = true, shape = Enum.Shape.Circle })
world.spawn({ name = "Tri", x = 300, y = 300, w = 60, h = 40, physics = true, solid = true, shape = "polygon",
    points = { {0.5, 0}, {1, 1}, {0, 1} } })
world.spawn({ name = "Ramp", x = 600, y = 300, w = 400, h = 20, rotation = 20, solid = true })
world.spawn({ name = "Roller", x = 640, y = 180, w = 30, h = 30, physics = true, solid = true, shape = "circle" })
)LUA"}});
        GameSession s;
        QVERIFY(startProject(s, dir));
        run(s, 1.5);
        const Entity* ball = s.world().findByName("Ball");
        QVERIFY2(std::abs(ball->y + ball->h - 400) < 1, qPrintable(QString::number(ball->y)));
        QVERIFY(ball->onGround);
        const Entity* tri = s.world().findByName("Tri");
        QVERIFY2(std::abs(tri->y + tri->h - 400) < 1, qPrintable(QString::number(tri->y)));
        QVERIFY(std::abs(std::remainder(tri->rotation, 360.0)) < 2);
        const Entity* roller = s.world().findByName("Roller");
        QVERIFY2(roller->x > 700, qPrintable(QString::number(roller->x)));   // it rolled down
        QVERIFY(std::abs(roller->rotation) > 30);                            // and turned
    }

    void oneWayPlatforms()
    {
        // Jumping up through a one-way platform, then landing on top of it.
        const QString dir = makeProject(tmp, "OneWay", {{"scripts/main.luau", R"LUA(
world.setGravity(0, 900)
world.spawn({ name = "Floor", x = 0, y = 400, w = 400, h = 20, solid = true })
world.spawn({ name = "Ledge", x = 50, y = 250, w = 300, h = 16, solid = true, oneWay = true })
local p = world.spawn({ name = "Player", x = 150, y = 360, w = 30, h = 40, physics = true, solid = true, lockRotation = true })
local f = world.spawn({ name = "Faller", x = 260, y = 180, w = 30, h = 30, physics = true, solid = true, lockRotation = true })
task.delay(0.5, function() p.vy = -700 end)
)LUA"}});
        GameSession s;
        QVERIFY(startProject(s, dir));
        run(s, 0.45);
        const Entity* player = s.world().findByName("Player");
        QVERIFY(std::abs(player->y + player->h - 400) < 1);   // under the ledge, on the floor
        const Entity* faller = s.world().findByName("Faller");
        QVERIFY2(std::abs(faller->y + faller->h - 250) < 1, qPrintable(QString::number(faller->y)));   // landed on top
        QVERIFY(faller->onGround);
        run(s, 1.5);
        QVERIFY2(std::abs(player->y + player->h - 250) < 1, qPrintable(QString::number(player->y)));  // jumped through, stands on it
        QVERIFY(player->onGround);
    }

    void sensors()
    {
        // A sensor detects the box falling through it, but doesn't stop it.
        const QString dir = makeProject(tmp, "Sensor", {{"scripts/main.luau", R"LUA(
world.setGravity(0, 900)
world.spawn({ name = "Floor", x = 0, y = 400, w = 400, h = 20, solid = true })
local zone = world.spawn({ name = "Zone", x = 0, y = 200, w = 400, h = 40, solid = true, sensor = true })
world.spawn({ name = "Box", x = 100, y = 50, w = 40, h = 40, physics = true, solid = true })
local touched = 0
zone:onTouch(function(other) if other.name == "Box" then touched += 1 end end)
task.delay(1.5, function() print("T sensor\ttouched=" .. touched) end)
)LUA"}});
        LogRecorder log;
        GameSession s;
        QVERIFY(startProject(s, dir));
        run(s, 1.6);
        const Entity* box = s.world().findByName("Box");
        QVERIFY(std::abs(box->y + box->h - 400) < 1);
        QCOMPARE(value(log.tagged("sensor"), "touched"), 1.0);
    }

    void sensorEvents()
    {
        // onSensorEnter / onSensorExit come from Box2D: a non-solid sensor
        // sees solid and non-solid bodies pass through, once each way.
        const QString dir = makeProject(tmp, "SensorEvents", {{"scripts/main.luau", R"LUA(
world.setGravity(0, 900)
world.spawn({ name = "Floor", x = 0, y = 600, w = 400, h = 20, solid = true })
local zone = world.spawn({ name = "Zone", className = "Sensor", x = 0, y = 200, w = 400, h = 40 })
world.spawn({ name = "Box", x = 100, y = 50, w = 40, h = 40, physics = true, solid = true })
world.spawn({ name = "Ghost", x = 250, y = 50, w = 20, h = 20, physics = true })   -- falls through solids
world.spawn({ name = "Still", x = 0, y = 400, w = 20, h = 20 })                    -- no body: never seen
local log = {}
zone:onSensorEnter(function(other) table.insert(log, "+" .. other.name) end)
zone:onSensorExit(function(other) table.insert(log, "-" .. other.name) end)
local ok = pcall(function() world.find("Floor"):onSensorEnter(function() end) end)
task.delay(1.0, function()
    table.sort(log)
    print("T events	list=" .. table.concat(log, ",") .. " notSensorErrors=" .. tostring(not ok))
end)
)LUA"}});
        LogRecorder log;
        GameSession s;
        QVERIFY(startProject(s, dir));
        run(s, 1.1);
        const QString events = log.tagged("events");
        QVERIFY2(events.contains("list=+Box,+Ghost,-Box,-Ghost "), qPrintable(events));
        QVERIFY2(events.contains("notSensorErrors=true"), qPrintable(events));
        QVERIFY(log.errors.isEmpty());
    }

    void chains()
    {
        // A chain hangs a weight from a fixed point; breaking a link drops it.
        const QString dir = makeProject(tmp, "Chain", {{"scripts/main.luau", R"LUA(
world.setGravity(0, 900)
local weight = world.spawn({ name = "Weight", x = 180, y = 300, w = 40, h = 40, physics = true, solid = true })
local chain = Joint.chain(weight, nil, { bx = 200, by = 100, links = 8, color = "silver" })
print(string.format("T made	links=%d joints=%d kind=%s tagged=%d", #chain.links, #chain.joints, chain.joints[1].kind, #world.findTagged("chain")))
task.delay(1.5, function()
    print(string.format("T hang	y=%.1f", weight.y + weight.h / 2))
    chain.links[4]:destroy()
end)
task.delay(2.5, function() print(string.format("T fell	y=%.1f alive=%s", weight.y, tostring(chain.joints[4].alive))) end)
local ok, err = pcall(function() Joint.chain(weight, nil, { links = 3 }) end)
print("T noEnd	ok=" .. tostring(ok))
)LUA"}});
        LogRecorder log;
        GameSession s;
        QVERIFY(startProject(s, dir));
        run(s, 1.4);
        QCOMPARE(int(s.physics().listJoints().size()), 9);
        run(s, 0.2);
        const QString made = log.tagged("made");
        QVERIFY2(made.contains("links=8 joints=9 kind=hinge tagged=8"), qPrintable(made));
        QVERIFY2(log.tagged("noEnd").contains("ok=false"), qPrintable(log.tagged("noEnd")));
        // Hanging: below the fixed point, roughly a chain's length (200) down.
        const double hang = value(log.tagged("hang"), "y");
        QVERIFY2(hang > 250 && hang < 345, qPrintable(log.tagged("hang")));
        run(s, 1.0);
        const QString fell = log.tagged("fell");
        QVERIFY2(value(fell, "y") > 600 && fell.contains("alive=false"), qPrintable(fell));
        QCOMPARE(int(s.physics().listJoints().size()), 7);   // the two at the broken link are gone
        QVERIFY(log.errors.isEmpty());
    }

    void fallenEntities()
    {
        // Project "Destroy fallen entities": bodies below the height go, with
        // their children; things that aren't bodies stay wherever they are.
        const QString dir = makeProject(tmp, "Fallen", {
            {"project.lumen", R"({ "lumen": 1, "name": "Fallen", "main": "scripts/main.luau", "destroyFallen": true, "fallenHeight": 400 })"},
            {"scripts/main.luau", R"LUA(
world.setGravity(0, 900)
local ball = world.spawn({ name = "Ball", x = 0, y = 0, w = 20, h = 20, physics = true })
world.spawn({ name = "Trail", parent = ball })
world.spawn({ name = "Deco", x = 0, y = 900, w = 20, h = 20 })            -- not a body: stays
world.spawn({ name = "Floor", x = 200, y = 300, w = 200, h = 20, solid = true })
world.spawn({ name = "Rests", x = 250, y = 200, w = 20, h = 20, physics = true, solid = true })
print("T height	h=" .. tostring(world.getFallenHeight()))
)LUA"}});
        LogRecorder log;
        GameSession s;
        QVERIFY(startProject(s, dir));
        QCOMPARE(value(log.tagged("height"), "h"), 400.0);
        run(s, 1.5);
        QVERIFY(!s.world().findByName("Ball"));
        QVERIFY(!s.world().findByName("Trail"));
        QVERIFY(s.world().findByName("Deco"));
        QVERIFY(s.world().findByName("Rests"));
        // Scripts can turn it off (nil) or move it; world.clear() keeps it.
        s.runCommand("world.clear() print('T kept	h=' .. tostring(world.getFallenHeight()))");
        QCOMPARE(value(log.tagged("kept"), "h"), 400.0);
        s.runCommand("world.setFallenHeight(nil) world.spawn({ name = \"Free\", w = 10, h = 10, physics = true })");
        run(s, 1.5);
        QVERIFY(s.world().findByName("Free"));
    }

    void debugOverlay()
    {
        // The Ctrl+3 overlay's data: contacts of a resting box, and last frame's rays.
        const QString dir = makeProject(tmp, "Debug", {{"scripts/main.luau", R"LUA(
world.setGravity(0, 900)
world.spawn({ name = "Floor", x = 0, y = 300, w = 400, h = 20, solid = true })
world.spawn({ name = "Box", x = 100, y = 240, w = 40, h = 40, physics = true, solid = true })
game.onUpdate(function()
    world.raycast(10, 0, 10, 1000)
    world.raycast(500, 0, 600, 0)
end)
)LUA"}});
        GameSession s;
        QVERIFY(startProject(s, dir));
        run(s, 1.0);
        const auto contacts = s.physics().debugContacts();
        QVERIFY(contacts.size() >= 2);   // a box on a floor: two corners
        for (const auto& c : contacts) {
            QVERIFY2(std::abs(c.point.y() - 300) < 2, qPrintable(QString::number(c.point.y())));
            QVERIFY(std::abs(std::abs(c.normal.y()) - 1) < 0.01);
        }
        const auto& rays = s.physics().debugRays();
        QCOMPARE(int(rays.size()), 2);
        QVERIFY(rays[0].hit && std::abs(rays[0].point.y() - 300) < 0.01);
        QVERIFY(!rays[1].hit);
    }

    void raycasts()
    {
        const QString dir = makeProject(tmp, "Rays", {{"scripts/main.luau", R"LUA(
local floor = world.spawn({ name = "Floor", x = 0, y = 400, w = 400, h = 20, solid = true })
local wall = world.spawn({ name = "Wall", x = 300, y = 0, w = 20, h = 400, solid = true })
local zone = world.spawn({ name = "Zone", x = 0, y = 200, w = 400, h = 20, solid = true, sensor = true })
local ball = world.spawn({ name = "Ball", x = 80, y = 100, w = 40, h = 40, shape = "circle", anchored = true })
local ledge = world.spawn({ name = "Ledge", x = 150, y = 300, w = 100, h = 10, solid = true, oneWay = true })
world.spawn({ name = "Ghost", x = 0, y = 350, w = 400, h = 10 })   -- no body: rays pass

local h = world.raycast(10, 0, 10, 1000)
print(string.format("T down\tname=%s y=%.2f nx=%.2f ny=%.2f dist=%.2f", h.entity.name, h.y, h.normalX, h.normalY, h.distance))
h = world.raycast(0, 50, 1000, 50)
print(string.format("T right\tname=%s x=%.2f nx=%.2f", h.entity.name, h.x, h.normalX))
h = world.raycast(100, 0, 100, 1000)
print(string.format("T circle\tname=%s y=%.2f", h.entity.name, h.y))
h = world.raycast(10, 0, 10, 1000, { sensors = true })
print(string.format("T sensors\tname=%s y=%.2f", h.entity.name, h.y))
h = world.raycast(200, 0, 200, 1000)
print(string.format("T fromAbove\tname=%s", h.entity.name))
h = world.raycast(200, 390, 200, 0, { ignore = wall })
print(string.format("T fromBelow\tnil=%s", tostring(h == nil)))
h = world.raycast(0, 50, 1000, 50, { ignore = { wall } })
print(string.format("T ignored\tnil=%s", tostring(h == nil)))
local all = world.raycastAll(100, 0, 100, 1000, { sensors = true })
local names = {}
for _, hit in all do table.insert(names, hit.entity.name) end
print("T all\tn=" .. #all .. " order=" .. table.concat(names, ","))
local spawned = world.spawn({ x = 0, y = 20, w = 400, h = 10, solid = true })
h = world.raycast(10, 0, 10, 1000)
print(string.format("T fresh\ty=%.2f same=%s", h.y, tostring(h.entity == spawned)))
)LUA"}});
        LogRecorder log;
        GameSession s;
        QVERIFY(startProject(s, dir));
        run(s, 0.05);
        const QString down = log.tagged("down");
        QVERIFY2(down.contains("name=Floor"), qPrintable(down));
        QCOMPARE(value(down, "y"), 400.0);
        QCOMPARE(value(down, "ny"), -1.0);
        QCOMPARE(value(down, "dist"), 400.0);
        const QString right = log.tagged("right");
        QVERIFY2(right.contains("name=Wall"), qPrintable(right));
        QCOMPARE(value(right, "x"), 300.0);
        QCOMPARE(value(right, "nx"), -1.0);
        const QString circle = log.tagged("circle");
        QVERIFY2(circle.contains("name=Ball") && std::abs(value(circle, "y") - 100) < 0.1, qPrintable(circle));
        QVERIFY2(log.tagged("sensors").contains("name=Zone"), qPrintable(log.tagged("sensors")));
        QVERIFY2(log.tagged("fromAbove").contains("name=Ledge"), qPrintable(log.tagged("fromAbove")));
        QVERIFY2(log.tagged("fromBelow").contains("nil=true"), qPrintable(log.tagged("fromBelow")));
        QVERIFY2(log.tagged("ignored").contains("nil=true"), qPrintable(log.tagged("ignored")));
        QVERIFY2(log.tagged("all").contains("n=3 order=Ball,Zone,Floor"), qPrintable(log.tagged("all")));
        const QString fresh = log.tagged("fresh");
        QVERIFY2(fresh.contains("same=true") && value(fresh, "y") == 20, qPrintable(fresh));
    }
};

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName("Lumen2DTests");
    TestPhysics t;
    return QTest::qExec(&t, argc, argv);
}

#include "test_physics.moc"
