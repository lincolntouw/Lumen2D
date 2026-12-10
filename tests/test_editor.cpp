// Editor pieces that don't need the main window: the script editor's keys,
// the image viewer, new-project templates, autocomplete data and the type
// checker's view of the API.

#include "TestUtil.h"
#include "editor/EditorSettings.h"
#include "core/PhysicsWorld.h"

#include "ImageDocument.h"
#include "NewProjectDialog.h"
#include "scene/SceneDocument.h"
#include "script/ApiDatabase.h"
#include "script/CodeEditor.h"
#include "script/TypeChecker.h"

#include "core/EntityClass.h"
#include "core/GameSession.h"
#include "core/GameWorld.h"
#include "core/widgets/LiveExplorer.h"
#include "core/widgets/PropertiesPanel.h"

#include <QAbstractProxyModel>
#include <QApplication>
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
        QCOMPARE(titles, QStringList({"Entity", "Transform", "Appearance", "Text", "Physics"}));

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
