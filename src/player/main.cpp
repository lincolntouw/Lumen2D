// Lumen2DPlayer entry point.
//
// Usage:
//   MyGame.exe                    runs the game in <exe folder>/game/
//   Lumen2DPlayer.exe <folder>    runs any project folder (handy for testing)
//   ... --demo                    forces demo mode (debug keybinds)

#include "PlayerWindow.h"

#include "core/BuildInfo.h"
#include "core/LogBus.h"
#include "core/Project.h"
#include "core/Theme.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QMessageBox>
#include <QTextStream>
#include <QTime>

using namespace lumen;

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    theme::applyDark(app);

    QStringList args = app.arguments();
    args.removeFirst();
    const bool forceDemo = args.removeAll("--demo") > 0;

    const QString gameDir = !args.isEmpty()
        ? QDir(args.first()).absolutePath()
        : QDir(app.applicationDirPath()).filePath("game");

    Project project;
    QString error;
    if (!QDir(gameDir).exists()) {
        QMessageBox::critical(nullptr, "Lumen2D", QStringLiteral("Game data folder not found:\n%1").arg(gameDir));
        return 1;
    }
    if (!Project::loadFromFolder(gameDir, &project, &error)) {
        QMessageBox::critical(nullptr, "Lumen2D", error);
        return 1;
    }

    BuildInfo build = BuildInfo::loadFromFolder(gameDir);
    if (forceDemo)
        build.demo = true;

    app.setApplicationName(project.name);

    // Every log line also goes to log.txt next to the exe - useful when a
    // player reports a bug.
    auto* logFile = new QFile(QDir(app.applicationDirPath()).filePath("log.txt"), &app);
    if (logFile->open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        QObject::connect(&LogBus::instance(), &LogBus::message, logFile,
                         [logFile](LogLevel level, const QString& text) {
            static const char* names[] = {"INFO", "WARN", "ERROR", "SYS"};
            QTextStream out(logFile);
            out << QTime::currentTime().toString("HH:mm:ss.zzz") << ' '
                << names[int(level)] << "  " << text << '\n';
            out.flush();
        });
    }

    PlayerWindow window(project, build);
    window.show();
    window.startGame();
    return app.exec();
}
