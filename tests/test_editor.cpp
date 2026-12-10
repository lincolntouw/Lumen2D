// Editor pieces that don't need the main window: the script editor's keys,
// the image viewer, new-project templates, autocomplete data and the type
// checker's view of the API.

#include "TestUtil.h"
#include "core/Scene.h"
#include "editor/EditorSettings.h"
#include "core/PhysicsWorld.h"

#include "ImageDocument.h"
#include "NewProjectDialog.h"
#include "scene/SceneDocument.h"
#include "script/ApiDatabase.h"
#include "script/CodeEditor.h"
#include "script/TypeChecker.h"

#include "core/EntityClass.h"
#include "core/EntityPainter.h"
#include "core/GameSession.h"
#include "core/GameWorld.h"
#include "core/widgets/LiveExplorer.h"
#include "core/widgets/PropertiesPanel.h"

#include <QAbstractProxyModel>
#include <QApplication>

#include <functional>
#include <QPainter>
#include <QToolButton>
#include <QTreeWidget>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QTextBlock>

using namespace lumen;
using namespace lumen::test;

namespace {

void key(QWidget* w, int k, Qt::KeyboardModifiers m = Qt::NoModifier, const QString& text = {})
{
    QKeyEvent so(QEvent::ShortcutOverride, k, m, text);
    QApplication::sendEvent(w, &so);
    QKeyEvent e(QEvent::KeyPress, k, m, text);
    QApplication::sendEvent(w, &e);
}

void type(QWidget* w, const QString& s)
{
    for (QChar c : s)
        key(w, 0, Qt::NoModifier, QString(c));
}

QString selected(const CodeEditor& ed)
{
    return ed.textCursor().selectedText().replace(QChar::ParagraphSeparator, '\n');
}

} // namespace

class TestEditor : public QObject
{
    Q_OBJECT
    QTemporaryDir tmp;
    CodeEditor* ed = nullptr;

    // Puts `text` in the editor with the cursor at `pos` (selecting from `anchor`).
    void reset(const QString& text, int pos, int anchor = -1)
    {
        ed->setPlainText(text);
        QTextCursor c = ed->textCursor();
        c.setPosition(anchor < 0 ? pos : anchor);
        c.setPosition(pos, QTextCursor::KeepAnchor);
        ed->setTextCursor(c);
    }

private slots:
    void initTestCase()
    {
        ed = new CodeEditor;
        ed->setFilePath(QDir(tmp.path()).filePath("x.luau"));
        ed->resize(600, 400);
        ed->show();
        QVERIFY(QTest::qWaitForWindowExposed(ed) || true);
    }
    void cleanupTestCase() { delete ed; }

    void init() { ed->setFilePath(QDir(tmp.path()).filePath("x.luau")); }

    void moveLines()
    {
        reset("a\nb\nc", 2);
        key(ed, Qt::Key_Up, Qt::AltModifier);
        QCOMPARE(ed->toPlainText(), "b\na\nc");
        QCOMPARE(ed->textCursor().blockNumber(), 0);
        key(ed, Qt::Key_Down, Qt::AltModifier);
        key(ed, Qt::Key_Down, Qt::AltModifier);
        QCOMPARE(ed->toPlainText(), "a\nc\nb");
        QCOMPARE(ed->textCursor().blockNumber(), 2);

        reset("1\n2\n3\n4", 2, 0);   // "1\n" selected
        key(ed, Qt::Key_Down, Qt::AltModifier);
        QCOMPARE(ed->toPlainText(), "2\n1\n3\n4");
        ed->undo();
        QCOMPARE(ed->toPlainText(), "1\n2\n3\n4");
    }

    void autoClose()
    {
        reset("", 0);
        type(ed, "print(");
        QCOMPARE(ed->toPlainText(), "print()");
        QCOMPARE(ed->textCursor().position(), 6);
        type(ed, "\"hi");
        QCOMPARE(ed->toPlainText(), "print(\"hi\")");
        type(ed, "\")");                         // types over the closers
        QCOMPARE(ed->toPlainText(), "print(\"hi\")");
        QCOMPARE(ed->textCursor().position(), 11);

        reset("x = ", 4);
        type(ed, "{");
        key(ed, Qt::Key_Return, Qt::NoModifier, "\r");
        QCOMPARE(ed->toPlainText(), "x = {\n    \n}");
        QCOMPARE(ed->textCursor().blockNumber(), 1);

        reset("f(", 2);
        type(ed, "[");
        key(ed, Qt::Key_Backspace);               // deletes the pair
        QCOMPARE(ed->toPlainText(), "f(");

        reset("it", 2);
        type(ed, "'s");                           // no pair after a letter
        QCOMPARE(ed->toPlainText(), "it's");

        reset("word", 4, 0);
        type(ed, "(");                            // wraps the selection
        QCOMPARE(ed->toPlainText(), "(word)");
        QCOMPARE(selected(*ed), "word");

        reset("-- a (comment", 13);
        type(ed, "(");                            // not in comments
        QCOMPARE(ed->toPlainText(), "-- a (comment(");

        ed->setFilePath(QDir(tmp.path()).filePath("notes.txt"));
        reset("", 0);
        type(ed, "(");                            // nor in text files
        QCOMPARE(ed->toPlainText(), "(");
    }

    void bracketMatching()
    {
        reset("f(a[1], {b})", 1);
        int marks = 0;
        for (const auto& x : ed->extraSelections())
            if (x.cursor.selectedText() == "(" || x.cursor.selectedText() == ")")
                ++marks;
        QCOMPARE(marks, 2);
    }

    void boxSelectionKeys()
    {
        reset("abcdef\nabcdef\nab\nabcdef", 1);
        for (int i = 0; i < 3; ++i)
            key(ed, Qt::Key_Down, Qt::ShiftModifier | Qt::AltModifier);
        key(ed, Qt::Key_Right, Qt::ShiftModifier | Qt::AltModifier);
        key(ed, Qt::Key_Right, Qt::ShiftModifier | Qt::AltModifier);
        QCOMPARE(ed->cursorCount(), 4);

        // Pressing a modifier on its own (starting a shortcut) keeps the cursors.
        key(ed, Qt::Key_Control, Qt::ControlModifier);
        key(ed, Qt::Key_Shift, Qt::ShiftModifier);
        key(ed, Qt::Key_Alt, Qt::AltModifier);
        QCOMPARE(ed->cursorCount(), 4);

        type(ed, "X");
        QCOMPARE(ed->toPlainText(), "aXdef\naXdef\naX\naXdef");

        key(ed, Qt::Key_Escape);
        QCOMPARE(ed->cursorCount(), 1);
    }

    void boxSelectionMouse()
    {
        reset("0123456789\n0123456789\n0123456789", 0);
        auto at = [&](int line, int col) {
            QTextCursor c(ed->document()->findBlockByNumber(line));
            c.setPosition(c.position() + col);
            return ed->cursorRect(c).center();
        };
        const QPoint p1 = at(0, 2), p2 = at(2, 5);
        const auto mods = Qt::ShiftModifier | Qt::AltModifier;
        QWidget* vp = ed->viewport();
        QMouseEvent press(QEvent::MouseButtonPress, p1, vp->mapToGlobal(p1), Qt::LeftButton, Qt::LeftButton, mods);
        QApplication::sendEvent(vp, &press);
        QMouseEvent move(QEvent::MouseMove, p2, vp->mapToGlobal(p2), Qt::NoButton, Qt::LeftButton, mods);
        QApplication::sendEvent(vp, &move);
        QMouseEvent release(QEvent::MouseButtonRelease, p2, vp->mapToGlobal(p2), Qt::LeftButton, Qt::NoButton, mods);
        QApplication::sendEvent(vp, &release);
        key(ed, Qt::Key_Delete);
        QCOMPARE(ed->toPlainText(), "0156789\n0156789\n0156789");
    }

    void switchingFilesDropsCursors()
    {
        reset("a\nb", 0);
        key(ed, Qt::Key_Down, Qt::ShiftModifier | Qt::AltModifier);
        QCOMPARE(ed->cursorCount(), 2);
        ed->setFilePath(QDir(tmp.path()).filePath("other.luau"));
        QCOMPARE(ed->cursorCount(), 1);
    }

    void imageViewer()
    {
        const QString path = QDir(tmp.path()).filePath("img.png");
        QImage img(4, 2, QImage::Format_ARGB32);
        img.fill(Qt::red);
        img.setPixelColor(0, 0, Qt::blue);
        QVERIFY(img.save(path));

        ImageDocument doc(path);
        QString error;
        QVERIFY2(doc.load(&error), qPrintable(error));
        QVERIFY(!doc.isModified());
        doc.rotate(90);
        QVERIFY(doc.isModified());
        doc.flip(true);
        doc.undo();                               // back to just the rotation
        QVERIFY2(doc.save(&error), qPrintable(error));
        QVERIFY(!doc.isModified());

        const QImage back(path);
        QCOMPARE(back.size(), QSize(2, 4));
        QCOMPARE(back.pixelColor(1, 0), QColor(Qt::blue));   // top-left went to top-right
        doc.undo();
        QVERIFY(doc.isModified());
        doc.redo();
        QVERIFY(!doc.isModified());
    }

    void sceneProperties()
    {
        const QString dir = makeProject(tmp, "SceneProps", {{"scenes/a.scene",
            R"JSON({ "lumen": 1, "entities": [ { "name": "A", "x": 0, "y": 0 }, { "name": "B", "x": 50, "y": 0, "w": 10 } ] })JSON"}});
        SceneDocument doc(QDir(dir).filePath("scenes/a.scene"), dir);
        QString error;
        QVERIFY2(doc.load(&error), qPrintable(error));
        doc.selectAll();

        auto groups = doc.propertyGroups();
        QStringList titles;
        for (const auto& g : groups)
            titles << g.title;
        QCOMPARE(titles, QStringList({"Entity", "Transform", "Appearance", "Text", "Physics", "Hitbox"}));

        auto row = [&](const QString& group, const QString& name) -> const PropertyRow* {
            for (const auto& g : groups)
                if (g.title == group)
                    for (const auto& r : g.rows)
                        if (r.name == name)
                            return &r;
            return nullptr;
        };
        QVERIFY(row("Entity", "Screen space (HUD)"));
        QVERIFY(row("Text", "Align"));
        QVERIFY(!row("Physics", "Velocity X"));      // runtime only
        QCOMPARE(row("Transform", "Width")->value, ""); // 32 and 10 differ

        PropertyEditResult r;
        QVERIFY(!row("Transform", "Width")->set("-5", r));
        QVERIFY(!r.error.isEmpty());
        QVERIFY(row("Transform", "Width")->set("50", r));
        groups = doc.propertyGroups();
        QCOMPARE(row("Transform", "Width")->value, "50");
        QVERIFY(doc.isModified());
        QVERIFY(row("Text", "Align")->set("Right", r));
        groups = doc.propertyGroups();
        QCOMPARE(row("Text", "Align")->value, "Right");
    }

    void templates_data()
    {
        QTest::addColumn<QString>("id");
        QTest::addColumn<QString>("scene");
        QTest::newRow("empty") << "empty" << "";
        QTest::newRow("platformer") << "platformer" << "";
        QTest::newRow("featuredemo") << "featuredemo" << "scenes/level.scene";
    }

    void templates()
    {
        QFETCH(QString, id);
        QFETCH(QString, scene);
        const QString dir = QDir(tmp.path()).filePath("Tpl_" + id);
        QString error;
        QVERIFY2(NewProjectDialog::createProject(dir, "My " + id, id, &error), qPrintable(error));
        Project p;
        QVERIFY2(Project::loadFromFolder(dir, &p, &error), qPrintable(error));
        QCOMPARE(p.name, "My " + id);
        if (!scene.isEmpty())
            QCOMPARE(p.startScene, scene);
        QVERIFY(QFile::exists(p.absolute(p.mainScript)));
        QVERIFY(QFile::exists(QDir(dir).filePath("types/lumen.d.luau")));

        // It runs for a second without errors.
        LogRecorder log;
        GameSession s;
        QVERIFY(startProject(s, dir));
        run(s, 1.0);
        QVERIFY2(log.errors.isEmpty(), qPrintable(log.errors.join('\n')));
        QVERIFY(!s.world().entities().empty() || id == "empty");
    }

    void unknownTemplateFails()
    {
        QString error;
        QVERIFY(!NewProjectDialog::createProject(QDir(tmp.path()).filePath("Nope"), "Nope", "nope", &error));
        QVERIFY(!error.isEmpty());
    }

    void autocompleteKnowsTheStdlib()
    {
        const ApiDatabase& db = ApiDatabase::instance();
        for (const char* lib : {"buffer", "vector", "bit32", "utf8", "debug", "math", "string", "table"}) {
            const auto* m = db.members(QStringLiteral("@") + lib);
            QVERIFY2(m && !m->isEmpty(), lib);
        }
        QVERIFY(db.member("@buffer", "readu8"));
        QVERIFY(db.member("@vector", "create"));
        QVERIFY(db.member("@math", "isnan"));
        QVERIFY(db.member("@string", "pack"));
        QVERIFY(db.global("gcinfo"));
        QVERIFY(db.global("newproxy"));
        QVERIFY(db.global("Enum"));
    }

    void typeCheckerKnowsTheApi()
    {
        const QString dir = makeProject(tmp, "Tc", {{"scripts/main.luau", ""}});
        TypeChecker& tc = TypeChecker::instance();
        tc.setProjectRoot(dir);
        const QString file = QDir(dir).filePath("scripts/main.luau");

        auto errorsIn = [&](const QString& code) {
            QStringList out;
            for (const Diagnostic& d : tc.check(file, code))
                if (d.severity == Diagnostic::Error)
                    out << QString("%1: %2").arg(d.line + 1).arg(d.message);
            return out;
        };

        const QStringList clean = errorsIn(
            "local p = world.spawn({ name = \"P\", x = 10, screenSpace = true, textXAlign = Enum.XAlignment.Right })\n"
            "p.x += 5\n"
            "local a: EnumItem = Enum.YAlignment.Bottom\n"
            "print(a.Name, a.Value, #Enum.XAlignment:GetEnumItems(), input.mouseScreenPosition())\n"
            "local b = buffer.create(4) buffer.writeu8(b, 0, 1)\n"
            "camera.follow(p) task.wait(1)\n");
        QVERIFY2(tc.definitionErrors().isEmpty(), qPrintable(tc.definitionErrors()));
        QVERIFY2(clean.isEmpty(), qPrintable(clean.join('\n')));

        // Signals, input events and sounds, with typed handlers.
        const QStringList signalCode = errorsIn(
            "local p = world.spawn({})\n"
            "local c: Connection = p.touched:connect(function(other) print(other.name) end)\n"
            "c:disconnect() print(c.connected)\n"
            "p.collided:connect(function(other, info) print(other.x, info.speed) end)\n"
            "game.updated:connect(function(dt) local n: number = dt end)\n"
            "input.keyPressed:connect(function(key) local k: string = key end)\n"
            "input.mousePressed:once(function(button, x, y) print(button, x + y) end)\n"
            "local s = Signal.new() s:connect(function(...) end) s:fire(1, 'a') s:disconnectAll()\n"
            "local snd = Sound.new('assets/a.wav', { volume = 0.5, looped = true }) snd:play() snd.speed = 2\n"
            "snd.ended:connect(function() end) Sound.play('assets/b.wav') Sound.setMasterVolume(1)\n"
            "task.spawn(function() local other: Entity = p.touchEnded:wait() end)\n"
            "game.window.resized:connect(function(w, h) print(w * h) end)\n");
        QVERIFY2(signalCode.isEmpty(), qPrintable(signalCode.join('\n')));
        // (Handlers get their parameter types from the signal in --!strict scripts.)
        QVERIFY(!errorsIn("--!strict\nworld.spawn({}).touched:connect(function(other) local n: number = other end)\n").isEmpty());
        QVERIFY(!errorsIn("--!strict\ngame.updated:connect(function(dt) local s: string = dt end)\n").isEmpty());
        QVERIFY(!errorsIn("game.updated:connect(function(dt: string) end)\n").isEmpty());
        QVERIFY(!errorsIn("Sound.new('a.wav'):rewind()\n").isEmpty());

        // The example projects and the New Project templates type-check cleanly.
        const QDir examples(QStringLiteral(QT_TESTCASE_SOURCEDIR) + "/../examples");
        QStringList projects;
        for (const QString& project : examples.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
            projects << examples.filePath(project);
        const QDir templates(QStringLiteral(QT_TESTCASE_SOURCEDIR) + "/../src/editor/resources/templates");
        for (const QString& t : templates.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
            projects << templates.filePath(t);
        QVERIFY(projects.size() >= 5);
        for (const QString& projectDir : projects) {
            const QString project = QFileInfo(projectDir).fileName();
            QDir scripts(projectDir + "/scripts");
            tc.setProjectRoot(projectDir);
            for (const QString& name : scripts.entryList({"*.luau"})) {
                QFile f(scripts.filePath(name));
                QVERIFY(f.open(QIODevice::ReadOnly));
                QStringList errors;
                for (const Diagnostic& d : tc.check(scripts.filePath(name), QString::fromUtf8(f.readAll())))
                    if (d.severity == Diagnostic::Error)
                        errors << QString("%1/%2:%3: %4").arg(project, name).arg(d.line + 1).arg(d.message);
                QVERIFY2(errors.isEmpty(), qPrintable(errors.join('\n')));
            }
        }
        tc.setProjectRoot(dir);

        QVERIFY(!errorsIn("world.spwn({})\n").isEmpty());
        QVERIFY(!errorsIn("local n: number = \"hi\"\n").isEmpty());
        QVERIFY(!errorsIn("print(Enum.XAlignment.Middle)\n").isEmpty());
    }

    void sceneClasses()
    {
        // Folder / sensor are a class (a drop-down and "Change Class"), not checkboxes.
        const QString dir = makeProject(tmp, "Classes", {{"scenes/a.scene",
            R"JSON({ "lumen": 1, "entities": [ { "name": "A", "x": 0, "y": 0 } ] })JSON"}});
        SceneDocument doc(QDir(dir).filePath("scenes/a.scene"), dir);
        QString error;
        QVERIFY2(doc.load(&error), qPrintable(error));
        doc.selectAll();

        auto rowNamed = [](const QList<PropertyGroup>& groups, const QString& name) -> const PropertyRow* {
            for (const auto& g : groups)
                for (const auto& r : g.rows)
                    if (r.name == name)
                        return &r;
            return nullptr;
        };
        QList<PropertyGroup> groups = doc.propertyGroups();
        QVERIFY(!rowNamed(groups, "Folder"));
        QVERIFY(!rowNamed(groups, "Sensor"));
        const PropertyRow* cls = rowNamed(groups, "Class");
        QVERIFY(cls);
        QCOMPARE(cls->value, "Entity");
        QCOMPARE(cls->choices, QStringList({"Entity", "Folder", "Sensor"}));

        PropertyEditResult r;
        QVERIFY(cls->set("Sensor", r));
        groups = doc.propertyGroups();
        QCOMPARE(rowNamed(groups, "Class")->value, "Sensor");
        QVERIFY(doc.scene().entities.front().sensor);

        doc.reclassSelected(EntityClass::Folder);
        QVERIFY(doc.scene().entities.front().folder);
        QVERIFY(!doc.scene().entities.front().sensor);
        groups = doc.propertyGroups();
        QCOMPARE(groups.first().title, "Folder");
        QCOMPARE(rowNamed(groups, "Class")->value, "Folder");
        QVERIFY(!rowNamed(groups, "Color"));   // folders only have a name
        doc.undo();
        QVERIFY(doc.scene().entities.front().sensor);
    }

    void liveExplorerKeepsUp()
    {
        // Thousands of entities coming and going: the tree is updated row by
        // row, and must end up exactly like a fresh one.
        const QString dir = makeProject(tmp, "LiveMany", {{"scripts/main.luau", R"LUA(
local live = {}
local n = 0
game.onUpdate(function(dt)
    n += 1
    for i = 1, 40 do
        local e = world.spawn({ name = `E{n}_{i}`, x = i, y = n })
        if i % 10 == 0 then world.spawn({ name = `Child{n}_{i}`, parent = e }) end
        table.insert(live, e)
    end
    for i = 1, 25 do   -- destroy some old ones (with their children)
        local k = (n * 7 + i * 13) % #live + 1
        live[k]:destroy()
        table.remove(live, k)
    end
end)
)LUA"}});
        GameSession s;
        QVERIFY(startProject(s, dir));
        LiveExplorer live(&s);
        live.refreshNow();
        auto shape = [](QTreeWidget* tree) {
            QStringList out;
            std::function<void(QTreeWidgetItem*, int)> walk = [&](QTreeWidgetItem* item, int depth) {
                out << QString(depth, ' ') + item->text(0);
                for (int i = 0; i < item->childCount(); ++i)
                    walk(item->child(i), depth + 1);
            };
            for (int i = 0; i < tree->topLevelItemCount(); ++i)
                walk(tree->topLevelItem(i), 0);
            return out;
        };
        for (int round = 0; round < 20; ++round) {
            run(s, 3.0 / 60);
            live.refreshNow();
        }
        LiveExplorer fresh(&s);
        fresh.refreshNow();
        const QStringList a = shape(live.entityTree()), b = shape(fresh.entityTree());
        QVERIFY(a.size() > 300);
        QCOMPARE(a, b);
    }

    void spritesheetPainting()
    {
        // A 2 x 2 sheet: red, green / blue, white. Frame 3 is blue; flipX mirrors.
        QPixmap sheet(4, 4);
        {
            QPainter p(&sheet);
            p.fillRect(0, 0, 2, 2, Qt::red);
            p.fillRect(2, 0, 2, 2, Qt::green);
            p.fillRect(0, 2, 2, 2, Qt::blue);
            p.fillRect(2, 2, 1, 2, Qt::white);   // frame 4: white left half, black right half
            p.fillRect(3, 2, 1, 2, Qt::black);
        }
        auto draw = [&](int frame, bool flip) {
            Entity e;
            e.w = 20; e.h = 20; e.sheetColumns = 2; e.sheetRows = 2; e.frame = frame; e.flipX = flip;
            QImage img(20, 20, QImage::Format_ARGB32);
            img.fill(Qt::transparent);
            QPainter p(&img);
            p.setRenderHint(QPainter::SmoothPixmapTransform, false);
            paintEntity(p, e, &sheet, QString(), nullptr);
            return img;
        };
        QCOMPARE(QColor(draw(1, false).pixel(10, 10)), QColor(Qt::red));
        QCOMPARE(QColor(draw(2, false).pixel(10, 10)), QColor(Qt::green));
        QCOMPARE(QColor(draw(3, false).pixel(10, 10)), QColor(Qt::blue));
        QCOMPARE(QColor(draw(4, false).pixel(3, 10)), QColor(Qt::white));
        QCOMPARE(QColor(draw(4, true).pixel(3, 10)), QColor(Qt::black));   // mirrored
        QCOMPARE(QColor(draw(99, false).pixel(10, 10)).name(), QColor(draw(4, false).pixel(10, 10)).name());   // clamped to the last
    }

    void liveExplorer()
    {
        const QString dir = makeProject(tmp, "Live", {{"scripts/main.luau", R"LUA(
local f = world.spawn({ name = "Stuff", className = "Folder" })
world.spawn({ name = "Coin", parent = f, shape = "circle" })
local p = world.spawn({ name = "Player", x = 0 })
world.spawn({ name = "Hat", parent = p })
world.spawn({ name = "Zone", className = "Sensor" })
local door = world.spawn({ name = "Door", x = 300, y = 0, w = 10, h = 60, physics = true })
Joint.hinge(door, nil, { x = 305, y = 0 })
game.onUpdate(function(dt) p.x += 100 * dt end)
)LUA"}});
        GameSession s;
        QVERIFY(startProject(s, dir));
        LiveExplorer live(&s);
        live.refreshNow();
        QTreeWidget* tree = live.entityTree();
        auto item = [&](const QString& name) -> QTreeWidgetItem* {
            const auto found = tree->findItems(name, Qt::MatchExactly | Qt::MatchRecursive);
            return found.isEmpty() ? nullptr : found.first();
        };
        QVERIFY(item("Stuff") && item("Player") && item("Coin") && item("Zone"));
        QVERIFY(!item("Stuff")->isExpanded());    // folders start collapsed
        QVERIFY(item("Player")->isExpanded());    // other parents open
        QCOMPARE(item("Zone")->text(1), "Sensor");
        QVERIFY(!item("Coin")->icon(0).isNull());

        // The user's choice survives the tree being rebuilt.
        item("Stuff")->setExpanded(true);
        s.runCommand("world.spawn({ name = \"New\" })");
        live.refreshNow();
        QVERIFY(item("New"));
        QVERIFY(item("Stuff")->isExpanded());

        // Studio's property rows, values updated in place.
        tree->setCurrentItem(item("Player"));
        auto* props = live.properties()->findChild<QTreeWidget*>();
        auto propItem = [&](const QString& name) -> QTreeWidgetItem* {
            const auto found = props->findItems(name, Qt::MatchExactly | Qt::MatchRecursive);
            return found.isEmpty() ? nullptr : found.first();
        };
        QVERIFY(propItem("Class"));
        QCOMPARE(propItem("Class")->text(1), "Entity");
        QVERIFY(!propItem("Folder") && !propItem("Sensor"));
        QTreeWidgetItem* x = propItem("X");
        QVERIFY(x);
        const QString before = x->text(1);
        run(s, 0.5);
        live.refreshNow();
        QCOMPARE(propItem("X"), x);   // same row, not rebuilt
        QVERIFY2(x->text(1) != before, qPrintable(x->text(1)));

        // Editing a row changes the running game.
        const PropertyRow* name = live.properties()->rowFor(propItem("Name"));
        PropertyEditResult r;
        QVERIFY(name && name->set("Hero", r));
        QVERIFY(s.world().findByName("Hero"));
        QVERIFY(propItem("Tags"));
        const PropertyRow* tags = live.properties()->rowFor(propItem("Tags"));
        QVERIFY(tags && tags->set("enemy, boss", r));
        QCOMPARE(s.world().findByName("Hero")->tags, QStringList({"enemy", "boss"}));

        // Joints: under their own collapsed item, with live, editable rows.
        QTreeWidgetItem* joints = item("Joints");
        QVERIFY(joints);
        QVERIFY(!joints->isExpanded());
        QTreeWidgetItem* hinge = item("Hinge: Door - (world)");
        QVERIFY(hinge);
        tree->setCurrentItem(hinge);
        QVERIFY(propItem("Kind"));
        QCOMPARE(propItem("Kind")->text(1), "hinge");
        const PropertyRow* motor = live.properties()->rowFor(propItem("Motor speed"));
        QVERIFY(motor && motor->set("90", r));
        const int handle = s.physics().listJoints().front().handle;
        QVERIFY(std::abs(s.physics().jointMotorSpeed(handle) - 90) < 0.01);
        s.runCommand("world.find(\"Door\"):destroy()");
        live.refreshNow();
        QVERIFY(!item("Joints"));   // the joint went with its entity
    }

    void autocompleteDoesNotFlicker()
    {
        reset("", 0);
        type(ed, "wo");
        QAbstractItemView* popup = nullptr;
        for (QWidget* w : QApplication::topLevelWidgets())
            if (w->objectName() == "CompleterPopup")
                popup = qobject_cast<QAbstractItemView*>(w);
        QVERIFY(popup);
        QVERIFY(popup->isVisible());
        auto* proxy = qobject_cast<QAbstractProxyModel*>(popup->model());
        QVERIFY(proxy && proxy->sourceModel());
        int refills = 0;
        connect(proxy->sourceModel(), &QAbstractItemModel::rowsRemoved, this, [&] { ++refills; });
        connect(proxy->sourceModel(), &QAbstractItemModel::modelReset, this, [&] { ++refills; });
        const int x = popup->x();
        int hidden = 0;
        for (QChar c : QString("rl")) {
            type(ed, QString(c));
            hidden += !popup->isVisible();
            QCOMPARE(popup->x(), x);   // anchored at the word, doesn't follow the cursor
        }
        QCOMPARE(hidden, 0);
        QCOMPARE(refills, 0);          // the list is filtered, not refilled
        QVERIFY(popup->model()->rowCount() >= 1);
        key(ed, Qt::Key_Escape);
    }

    void colorPicking()
    {
        using Span = CodeEditor::ColorSpan;
        // What counts as a colour, and what it is.
        QList<Span> spans = CodeEditor::colorsInLine(
            "local a, b = Color.new(1, 0.5, 0), Color.fromRGB(0, 128, 255, 128) e.color = \"#00ff00\" -- Color.new(0, 0, 0)");
        QCOMPARE(spans.size(), 3);   // not the one in the comment
        QCOMPARE(spans[0].form, "new");
        QVERIFY(spans[0].parsed && spans[0].closed);
        QCOMPARE(spans[0].color, QColor::fromRgbF(1, 0.5f, 0));
        QCOMPARE(spans[1].form, "fromRGB");
        QCOMPARE(spans[1].color, QColor(0, 128, 255, 128));
        QCOMPARE(spans[2].form, "hex");
        QCOMPARE(spans[2].color, QColor(0, 255, 0));
        spans = CodeEditor::colorsInLine("x = Color.fromHex(\"orange\") y = Color.fromHSV(t, 1, 1) z = Color.new(");
        QCOMPARE(spans.size(), 3);
        QVERIFY(spans[0].parsed);                // a colour name
        QVERIFY(!spans[1].parsed);               // t isn't a number: no swatch, still pickable
        QVERIFY(!spans[2].closed);               // being typed

        // Written back in the same form.
        Span s;
        s.form = "new";
        QCOMPARE(CodeEditor::colorText(s, QColor(255, 0, 0)), "Color.new(1, 0, 0)");
        s.form = "fromRGB";
        QCOMPARE(CodeEditor::colorText(s, QColor(10, 20, 30, 40)), "Color.fromRGB(10, 20, 30, 40)");
        s.form = "fromHex";
        QCOMPARE(CodeEditor::colorText(s, QColor(255, 136, 0)), "Color.fromHex(\"#ff8800\")");
        s.form = "hex";
        QCOMPARE(CodeEditor::colorText(s, QColor(255, 136, 0)), "#ff8800");

        // Picking replaces the call at the cursor (one undo step).
        reset("p.color = Color.fromRGB(1, 2, 3) -- ok", 26);
        QVERIFY(ed->colorChip()->isVisibleTo(ed));   // inside the brackets: the chip
        QVERIFY(ed->replaceColorAtCursor(QColor(255, 0, 128)));
        QCOMPARE(ed->toPlainText(), "p.color = Color.fromRGB(255, 0, 128) -- ok");
        ed->undo();
        QCOMPARE(ed->toPlainText(), "p.color = Color.fromRGB(1, 2, 3) -- ok");
        // Typing Color.new( shows the chip right away.
        reset("", 0);
        type(ed, "c = Color.new(");
        QVERIFY(ed->colorChip()->isVisibleTo(ed));
        QVERIFY(ed->replaceColorAtCursor(QColor(0, 0, 255)));
        QCOMPARE(ed->toPlainText(), "c = Color.new(0, 0, 1)");
        // A hex string: only what's between the quotes.
        reset("e.color = \"#123456\"", 13);
        QVERIFY(!ed->colorChip()->isVisibleTo(ed));   // no chip for strings (the swatch and Ctrl+Shift+C work)
        QVERIFY(ed->replaceColorAtCursor(QColor(255, 255, 255)));
        QCOMPARE(ed->toPlainText(), "e.color = \"#ffffff\"");
        reset("print(1)", 3);
        QVERIFY(!ed->colorChip()->isVisibleTo(ed));
        QVERIFY(!ed->replaceColorAtCursor(Qt::red));
    }

    void sceneJoints()
    {
        const QString dir = makeProject(tmp, "SceneJoints", {{"scenes/a.scene",
            R"JSON({ "lumen": 1, "entities": [ { "name": "Door", "x": 0, "y": 0, "w": 20, "h": 100 },
                                                 { "name": "Frame", "x": 100, "y": 0, "w": 20, "h": 100 } ] })JSON"}});
        const QString path = QDir(dir).filePath("scenes/a.scene");
        SceneDocument doc(path, dir);
        QString error;
        QVERIFY2(doc.load(&error), qPrintable(error));
        auto rowNamed = [](const QList<PropertyGroup>& groups, const QString& name) -> const PropertyRow* {
            for (const auto& g : groups)
                for (const auto& r : g.rows)
                    if (r.name == name)
                        return &r;
            return nullptr;
        };
        doc.selectAll();
        doc.addJoint(PhysicsWorld::JointKind::Hinge);
        QCOMPARE(int(doc.scene().joints.size()), 1);
        const SceneJoint j = doc.scene().joints.front();
        QCOMPARE(j.name, "Hinge");
        QVERIFY(j.a && j.b && j.a != j.b);
        QCOMPARE(doc.scene().jointPointA(j), QPointF(60, 50));   // halfway between the centres
        QCOMPARE(doc.selectedJoint(), j.id);
        QCOMPARE(doc.selectionTitle(), "Hinge");

        // Its rows: switch it to a rope tied to the world, give the hinge a motor...
        QList<PropertyGroup> groups = doc.propertyGroups();
        QVERIFY(rowNamed(groups, "Motor") && !rowNamed(groups, "Motor speed (deg/s)"));
        PropertyEditResult r;
        QVERIFY(rowNamed(groups, "Motor")->set("true", r));
        groups = doc.propertyGroups();
        QVERIFY(rowNamed(groups, "Motor speed (deg/s)"));   // shows once it's on
        QVERIFY(rowNamed(groups, "Name")->set("DoorHinge", r));
        groups = doc.propertyGroups();
        QVERIFY(rowNamed(groups, "Entity B")->set("(world)", r));
        QCOMPARE(doc.scene().joints.front().b, 0);
        groups = doc.propertyGroups();
        QVERIFY(!rowNamed(groups, "Entity A")->set("Nope", r));   // not an entity
        QVERIFY(rowNamed(groups, "Kind")->set("rope", r));
        groups = doc.propertyGroups();
        QVERIFY(rowNamed(groups, "World point Y"));
        QVERIFY(!rowNamed(groups, "Motor"));
        doc.undo();
        QCOMPARE(doc.scene().joints.front().kind, PhysicsWorld::JointKind::Hinge);

        // Saved and loaded with the scene.
        QVERIFY(doc.save(&error));
        Scene loaded;
        QVERIFY(Scene::load(path, &loaded, &error));
        QCOMPARE(int(loaded.joints.size()), 1);
        QCOMPARE(loaded.joints.front().name, "DoorHinge");
        QVERIFY(loaded.joints.front().motor);
        QCOMPARE(loaded.entities[size_t(loaded.indexOf(loaded.joints.front().a))].name, "Door");

        // Deleting an entity takes its joints along; undo brings both back.
        doc.selectJoint(0);
        doc.selectAll();
        doc.deleteSelected();
        QVERIFY(doc.scene().joints.empty());
        doc.undo();
        QCOMPARE(int(doc.scene().joints.size()), 1);
        // Deleting the selected joint alone.
        doc.selectJoint(doc.scene().joints.front().id);
        doc.deleteSelected();
        QVERIFY(doc.scene().joints.empty());
        QCOMPARE(int(doc.scene().entities.size()), 2);
    }

    void tableKeySuggestions()
    {
        QAbstractItemView* popup = nullptr;
        for (QWidget* w : QApplication::topLevelWidgets())
            if (w->objectName() == "CompleterPopup")
                popup = qobject_cast<QAbstractItemView*>(w);
        QVERIFY(popup);
        auto names = [&] {
            QStringList out;
            for (int i = 0; i < popup->model()->rowCount(); ++i)
                out << popup->model()->index(i, 0).data().toString();
            return out;
        };
        EditorSettings& s = EditorSettings::instance();
        const bool was = s.tableKeySuggestions;
        s.tableKeySuggestions = true;

        reset("", 0);
        type(ed, "world.spawn({");
        QVERIFY(popup->isVisible());               // nothing typed yet, keys listed
        QVERIFY(names().contains("name"));
        QVERIFY(names().contains("tags"));
        key(ed, Qt::Key_Escape);
        type(ed, "name = \"a\",");
        QVERIFY(popup->isVisible());               // a new key again
        QVERIFY(!names().contains("name"));        // already written
        QVERIFY(names().contains("x"));
        key(ed, Qt::Key_Escape);
        type(ed, " x = 1 ");
        QVERIFY(!popup->isVisible());              // a space after a value isn't a new key

        // Only while typing a new key: a space keeps it open, Escape then a
        // space doesn't bring it back, and leaving the table closes it.
        reset("", 0);
        type(ed, "world.spawn({");
        QVERIFY(popup->isVisible());
        type(ed, " ");
        QVERIFY(popup->isVisible());               // still the same new key
        key(popup, Qt::Key_Escape);                // (the open list gets the keys)
        QVERIFY(!popup->isVisible());
        type(ed, " ");
        QVERIFY(!popup->isVisible());              // closed stays closed
        type(ed, "na");
        QVERIFY(popup->isVisible());               // typing a key: filtered list
        QVERIFY(names().contains("name"));
        const int inside = ed->textCursor().position();
        ed->moveCursor(QTextCursor::Start);        // e.g. a click before the call
        QVERIFY(!popup->isVisible());              // left the table: gone
        QTextCursor back = ed->textCursor();
        back.setPosition(inside);
        ed->setTextCursor(back);
        QVERIFY(!popup->isVisible());              // coming back doesn't reopen it
        type(ed, ",");
        QVERIFY(popup->isVisible());
        type(ed, "}");
        QVERIFY(!popup->isVisible());              // closing the table closes it

        // Typed option tables of other calls too.
        reset("", 0);
        type(ed, "Joint.chain(a, nil, {");
        QVERIFY(popup->isVisible());
        QVERIFY(names().contains("links"));
        key(ed, Qt::Key_Escape);

        // Off: nothing until you type a letter.
        s.tableKeySuggestions = false;
        reset("", 0);
        type(ed, "world.spawn({");
        QVERIFY(!popup->isVisible());
        type(ed, "na");
        QVERIFY(popup->isVisible());
        key(ed, Qt::Key_Escape);
        s.tableKeySuggestions = was;
    }
};

int main(int argc, char** argv)
{
    Q_INIT_RESOURCE(editor);
    QApplication app(argc, argv);
    QApplication::setOrganizationName("Lumen2DTests");   // keeps the user's editor settings out of it
    TestEditor t;
    return QTest::qExec(&t, argc, argv);
}

#include "test_editor.moc"
