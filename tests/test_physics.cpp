// Physics regressions, each one a bug that was fixed once:
//   - landing on a platform's edge or corner must not sink into it
//   - running over a floor made of tiles must not bump or stall at the seams
// The scripts measure and print; the test checks the numbers.

#include "TestUtil.h"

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
};

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName("Lumen2DTests");
    TestPhysics t;
    return QTest::qExec(&t, argc, argv);
}

#include "test_physics.moc"
