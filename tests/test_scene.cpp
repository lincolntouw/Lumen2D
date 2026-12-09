// Saving and loading: every entity property must survive a .scene round trip,
// and project.lumen must keep its fields. Guards the shared property table
// (core/EntityProperties) that Scene, the explorers and the scripts all use.

#include "TestUtil.h"

#include "core/EntityProperties.h"
#include "core/Scene.h"

#include <QApplication>
#include <QJsonDocument>

using namespace lumen;
using namespace lumen::test;

namespace {

// An entity with every property set to something that isn't its default.
Entity unusual()
{
    Entity e;
    e.id = 7;
    e.name = "Everything";
    e.x = 12.5; e.y = -40; e.w = 64; e.h = 18; e.rotation = 33;
    e.color = QColor("#123456");
    e.image = "assets/a.png";
    e.text = "Hello\nthere";
    e.visible = false;
    e.screenSpace = true;
    e.font = "assets/pixel.ttf";
    e.textSize = 22;
    e.textColor = QColor("#ff8800");
    e.bold = e.italic = e.underline = true;
    e.textScaled = true;
    e.textWrap = false;
    e.textXAlign = TextAlign::End;
    e.textYAlign = TextAlign::Start;
    e.z = 5;
    e.solid = true;
    e.physics = true;
    e.anchored = true;
    e.gravityScale = 0.5;
    e.mass = 2.5;
    e.friction = 0.2;
    e.bounciness = 0.7;
    e.lockRotation = true;
    return e;
}

void compareEntities(const Entity& a, const Entity& b)
{
    QCOMPARE(b.name, a.name);
    QCOMPARE(b.x, a.x); QCOMPARE(b.y, a.y); QCOMPARE(b.w, a.w); QCOMPARE(b.h, a.h);
    QCOMPARE(b.rotation, a.rotation);
    QCOMPARE(b.color.name(), a.color.name());
    QCOMPARE(b.image, a.image);
    QCOMPARE(b.text, a.text);
    QCOMPARE(b.visible, a.visible);
    QCOMPARE(b.screenSpace, a.screenSpace);
    QCOMPARE(b.font, a.font);
    QCOMPARE(b.textSize, a.textSize);
    QCOMPARE(b.textColor.name(), a.textColor.name());
    QCOMPARE(b.bold, a.bold); QCOMPARE(b.italic, a.italic); QCOMPARE(b.underline, a.underline);
    QCOMPARE(b.textScaled, a.textScaled);
    QCOMPARE(b.textWrap, a.textWrap);
    QCOMPARE(int(b.textXAlign), int(a.textXAlign));
    QCOMPARE(int(b.textYAlign), int(a.textYAlign));
    QCOMPARE(b.z, a.z);
    QCOMPARE(b.solid, a.solid);
    QCOMPARE(b.physics, a.physics);
    QCOMPARE(b.anchored, a.anchored);
    QCOMPARE(b.gravityScale, a.gravityScale);
    QCOMPARE(b.mass, a.mass);
    QCOMPARE(b.friction, a.friction);
    QCOMPARE(b.bounciness, a.bounciness);
    QCOMPARE(b.lockRotation, a.lockRotation);
    QCOMPARE(b.folder, a.folder);
}

} // namespace

class TestScene : public QObject
{
    Q_OBJECT
    QTemporaryDir tmp;

private slots:
    void everyPropertyRoundTrips()
    {
        const Entity a = unusual();
        const Entity b = Scene::fromJson(Scene::toJson(a));
        compareEntities(a, b);
    }

    void propertyTable()
    {
        // Every property shows as text and reads back the same (the editors use this).
        const Entity a = unusual();
        QSet<QString> keys;
        for (const EntityProperty& p : entityProperties()) {
            QVERIFY2(!keys.contains(p.key), p.key);
            keys.insert(p.key);
            QCOMPARE(findEntityProperty(QString(p.key)), &p);
            Entity b;
            const QString err = p.fromText(b, p.toText(a));
            QVERIFY2(err.isEmpty(), qPrintable(QString("%1: %2").arg(p.key, err)));
            QCOMPARE(p.toText(b), p.toText(a));
        }
        QVERIFY(!findEntityProperty("parent"));   // handled by each user (needs the world)

        Entity e;
        QVERIFY(!findEntityProperty("mass")->fromText(e, "0").isEmpty());
        QVERIFY(!findEntityProperty("friction")->fromText(e, "-1").isEmpty());
        QVERIFY(!findEntityProperty("name")->fromText(e, "  ").isEmpty());
        QVERIFY(!findEntityProperty("textXAlign")->fromText(e, "top").isEmpty());
        QVERIFY(findEntityProperty("textXAlign")->fromText(e, "right").isEmpty());
        QCOMPARE(int(e.textXAlign), int(TextAlign::End));
    }

    void velocityIsNotSaved()
    {
        // Velocities are runtime state: scenes always start at rest.
        Entity e = unusual();
        e.vx = 3; e.vy = -4; e.angularVelocity = 90;
        const Entity b = Scene::fromJson(Scene::toJson(e));
        QCOMPARE(b.vx, 0.0); QCOMPARE(b.vy, 0.0); QCOMPARE(b.angularVelocity, 0.0);
    }

    void defaultsAreNotWritten()
    {
        // A plain entity saves only its name and position, so files stay small
        // and readable.
        Entity e;
        e.name = "Plain";
        const QJsonObject o = Scene::toJson(e);
        QVERIFY2(o.size() <= 5, QJsonDocument(o).toJson(QJsonDocument::Compact).constData());
        compareEntities(e, Scene::fromJson(o));
    }

    void missingPropertiesUseDefaults()
    {
        const Entity e = Scene::fromJson(QJsonObject{{"name", "Old"}});
        compareEntities(Entity{ [] { Entity d; d.name = "Old"; return d; }() }, e);
    }

    void fileRoundTripKeepsHierarchy()
    {
        Scene s;
        Entity folder; folder.id = 1; folder.name = "Group"; folder.folder = true;
        Entity child = unusual(); child.id = 2; child.parent = 1;
        Entity grandchild; grandchild.id = 3; grandchild.name = "Leaf"; grandchild.parent = 2;
        Entity top; top.id = 4; top.name = "Top";
        s.entities = {folder, child, grandchild, top};

        const QString path = QDir(tmp.path()).filePath("a.scene");
        QString error;
        QVERIFY2(s.save(path, &error), qPrintable(error));
        Scene back;
        QVERIFY2(Scene::load(path, &back, &error), qPrintable(error));
        QCOMPARE(int(back.entities.size()), 4);
        QCOMPARE(back.entities[0].name, "Group");
        QVERIFY(back.entities[0].folder);
        compareEntities(child, back.entities[1]);
        QCOMPARE(back.entities[1].parent, back.entities[0].id);
        QCOMPARE(back.entities[2].parent, back.entities[1].id);
        QCOMPARE(back.entities[3].parent, 0);
    }

    void realSceneRoundTrips()
    {
        // The Feature Demo's scene, loaded and saved again, must come out the same.
        const QString path = QStringLiteral(QT_TESTCASE_SOURCEDIR) + "/../examples/FeatureDemo/scenes/level.scene";
        QFile f(path);
        QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable(path));
        const QJsonArray original = QJsonDocument::fromJson(f.readAll()).object().value("entities").toArray();
        QVERIFY(original.size() > 5);
        Scene s;
        QString error;
        QVERIFY2(Scene::load(path, &s, &error), qPrintable(error));
        const QJsonArray again = Scene::toJsonList(s.entities);
        QCOMPARE(again.size(), original.size());
        for (int i = 0; i < original.size(); ++i)
            QVERIFY2(again[i] == original[i],
                     qPrintable(QJsonDocument(original[i].toObject()).toJson(QJsonDocument::Compact) + "  became  "
                                + QJsonDocument(again[i].toObject()).toJson(QJsonDocument::Compact)));
    }

    void badFilesFail()
    {
        const QString path = QDir(tmp.path()).filePath("bad.scene");
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{ not json");
        f.close();
        Scene s;
        QString error;
        QVERIFY(!Scene::load(path, &s, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!Scene::load(QDir(tmp.path()).filePath("missing.scene"), &s, &error));
    }

    void projectRoundTrip()
    {
        const QString dir = makeProject(tmp, "Proj", {{"scripts/main.luau", ""}});
        Project p;
        QString error;
        QVERIFY(Project::loadFromFolder(dir, &p, &error));
        QCOMPARE(p.name, "Proj");
        p.name = "Renamed Game";
        p.icon = "assets/icon.png";
        p.startScene = "scenes/level.scene";
        QVERIFY2(p.save(&error), qPrintable(error));

        Project back;
        QVERIFY(Project::loadFromFolder(dir, &back, &error));
        QCOMPARE(back.name, "Renamed Game");
        QCOMPARE(back.icon, "assets/icon.png");
        QCOMPARE(back.startScene, "scenes/level.scene");
        QCOMPARE(back.mainScript, "scripts/main.luau");
        QCOMPARE(QDir(back.rootDir), QDir(dir));
    }
};

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    TestScene t;
    return QTest::qExec(&t, argc, argv);
}

#include "test_scene.moc"
