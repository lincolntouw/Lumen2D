// Exporting a game: the exe, the copied project, the demo flag and the icon.

#include "TestUtil.h"

#include "build/BuildTask.h"
#include "build/GameBuilder.h"

#include <QApplication>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QSignalSpy>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

using namespace lumen;
using namespace lumen::test;

class TestBuild : public QObject
{
    Q_OBJECT
    QTemporaryDir tmp;

    QString project()
    {
        const QString dir = makeProject(tmp, "Icon Game", {{"scripts/main.luau", "print('hi')"}});
        QImage img(300, 200, QImage::Format_ARGB32);   // not square, not an icon size
        img.fill(Qt::transparent);
        QPainter(&img).fillRect(0, 0, 150, 200, QColor(220, 30, 30));
        QDir().mkpath(dir + "/assets");
        img.save(dir + "/assets/logo.png");
        return dir;
    }

private slots:
    void initTestCase()
    {
        QVERIFY2(QFile::exists(QDir(GameBuilder::runtimeDir()).filePath("Lumen2DPlayer.exe")),
                 qPrintable("no player runtime in " + GameBuilder::runtimeDir() + " (set LUMEN_RUNTIME_DIR)"));
    }

    void exportWithIcon()
    {
        Project p;
        QString error;
        QVERIFY(Project::loadFromFolder(project(), &p, &error));
        p.icon = "assets/logo.png";

        const QString out = QDir(tmp.path()).filePath("out");
        const BuildResult r = GameBuilder::build(p, {out, true});
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(QFileInfo(r.exePath).fileName(), "Icon Game.exe");
        QVERIFY(QFile::exists(QDir(out).filePath("game/scripts/main.luau")));
        QVERIFY(QFile::exists(QDir(out).filePath("game/project.lumen")));

        QFile info(QDir(out).filePath("game/build.json"));
        QVERIFY(info.open(QIODevice::ReadOnly));
        QCOMPARE(QJsonDocument::fromJson(info.readAll()).object().value("demo").toBool(), true);

#ifdef Q_OS_WIN
        HMODULE exe = LoadLibraryExW(reinterpret_cast<LPCWSTR>(r.exePath.utf16()), nullptr, LOAD_LIBRARY_AS_DATAFILE);
        QVERIFY(exe);
        HRSRC group = FindResourceW(exe, L"IDI_ICON1", MAKEINTRESOURCEW(14) /* RT_GROUP_ICON */);
        const DWORD size = group ? SizeofResource(exe, group) : 0;
        FreeLibrary(exe);
        QVERIFY2(group, "the exe has no IDI_ICON1 icon group");
        QVERIFY(size >= 6 + 14 * 4);   // header + several sizes
#endif
    }

    void badIconKeepsThePreviousBuild()
    {
        Project p;
        QString error;
        QVERIFY(Project::loadFromFolder(project(), &p, &error));
        const QString out = QDir(tmp.path()).filePath("out2");
        BuildResult r = GameBuilder::build(p, {out, false});
        QVERIFY2(r.ok, qPrintable(r.error));

        p.icon = "assets/missing.png";
        r = GameBuilder::build(p, {out, false});
        QVERIFY(!r.ok);
        QVERIFY(r.error.contains("icon", Qt::CaseInsensitive));
        QVERIFY(QFile::exists(QDir(out).filePath("Icon Game.exe")));   // not cleared
    }

    void reportsProgress()
    {
        Project p;
        QString error;
        QVERIFY(Project::loadFromFolder(project(), &p, &error));
        QStringList stages;
        int lastDone = -1, lastTotal = 0;
        bool monotonic = true;
        BuildCallbacks cb;
        cb.progress = [&](const QString& stage, int done, int total) {
            if (stages.isEmpty() || stages.last() != stage)
                stages << stage;
            monotonic = monotonic && done >= lastDone;
            lastDone = done;
            lastTotal = total;
        };
        const BuildResult r = GameBuilder::build(p, {QDir(tmp.path()).filePath("out3"), false}, cb);
        QVERIFY2(r.ok, qPrintable(r.error));
        QVERIFY(monotonic);
        QVERIFY(lastTotal > 10);
        QCOMPARE(lastDone, lastTotal);
        QVERIFY2(stages.contains("Copying the player") && stages.contains("Copying game files") && stages.last() == "Done",
                 qPrintable(stages.join(", ")));
    }

    void cancelRemovesTheHalfBuild()
    {
        Project p;
        QString error;
        QVERIFY(Project::loadFromFolder(project(), &p, &error));
        const QString out = QDir(tmp.path()).filePath("out4");
        int files = 0;
        BuildCallbacks cb;
        cb.progress = [&](const QString&, int done, int) { files = done; };
        cb.cancelled = [&] { return files >= 3; };
        const BuildResult r = GameBuilder::build(p, {out, false}, cb);
        QVERIFY(!r.ok);
        QVERIFY(r.cancelled);
        QVERIFY(!QDir(out).exists());

        // And the next build into the same folder works.
        QVERIFY(GameBuilder::build(p, {out, false}).ok);
    }

    void buildsOnAWorkerThread()
    {
        Project p;
        QString error;
        QVERIFY(Project::loadFromFolder(project(), &p, &error));
        BuildTask task(p, {QDir(tmp.path()).filePath("out5"), false});
        QSignalSpy progress(&task, &BuildTask::progress);
        QSignalSpy finished(&task, &BuildTask::finished);
        task.start();
        QVERIFY(finished.wait(60000));
        const auto result = finished.first().first().value<BuildResult>();
        QVERIFY2(result.ok, qPrintable(result.error));
        QVERIFY(progress.size() > 2);
        QTRY_VERIFY(!task.isRunning());
    }

    void cancelWhileRunning()
    {
        Project p;
        QString error;
        QVERIFY(Project::loadFromFolder(project(), &p, &error));
        const QString out = QDir(tmp.path()).filePath("out6");
        BuildTask task(p, {out, false});
        QSignalSpy finished(&task, &BuildTask::finished);
        connect(&task, &BuildTask::progress, &task, [&](const QString&, int done, int) {
            if (done > 0)
                task.cancel();
        });
        task.start();
        QVERIFY(finished.wait(60000));
        QVERIFY(finished.first().first().value<BuildResult>().cancelled);
        QVERIFY(!QDir(out).exists());
    }

    void refusesToClearForeignFolders()
    {
        Project p;
        QString error;
        QVERIFY(Project::loadFromFolder(project(), &p, &error));
        const QString out = QDir(tmp.path()).filePath("mine");
        QDir().mkpath(out);
        QFile keep(out + "/important.txt");
        QVERIFY(keep.open(QIODevice::WriteOnly));
        keep.write("don't delete me");
        keep.close();

        const BuildResult r = GameBuilder::build(p, {out, false});
        QVERIFY(!r.ok);
        QVERIFY(QFile::exists(out + "/important.txt"));
    }
};

int main(int argc, char** argv)
{
    Q_INIT_RESOURCE(editor);
    QApplication app(argc, argv);
    TestBuild t;
    return QTest::qExec(&t, argc, argv);
}

#include "test_build.moc"
