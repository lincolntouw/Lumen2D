#pragma once
// Helpers shared by the tests: throwaway projects, a log recorder, and running
// a game for a fixed number of 1/60 s frames (GameSession manual stepping), so
// physics and timers behave the same on every run.

#include "core/GameSession.h"
#include "core/LogBus.h"
#include "core/Project.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QRegularExpression>
#include <QStringList>
#include <QTemporaryDir>
#include <QtTest>

#include <cmath>

namespace lumen::test {

// Writes `files` (path relative to the project -> contents) into a new folder
// inside `tmp`, adds a project.lumen if there isn't one, and returns its path.
inline QString makeProject(const QTemporaryDir& tmp, const QString& name, const QMap<QString, QByteArray>& files)
{
    const QString dir = QDir(tmp.path()).filePath(name);
    QDir().mkpath(dir);
    for (auto it = files.begin(); it != files.end(); ++it) {
        const QString path = QDir(dir).filePath(it.key());
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly))
            qFatal("can't write %s", qPrintable(path));
        f.write(it.value());
    }
    if (!files.contains("project.lumen")) {
        QFile f(QDir(dir).filePath("project.lumen"));
        f.open(QIODevice::WriteOnly);
        f.write(QStringLiteral(R"({ "lumen": 1, "name": "%1", "main": "scripts/main.luau" })").arg(name).toUtf8());
    }
    return dir;
}

// Records everything written to Output while it exists.
class LogRecorder
{
public:
    LogRecorder()
    {
        m_conn = QObject::connect(&log(), &LogBus::message, [this](LogLevel level, const QString& text) {
            lines << text;
            if (level == LogLevel::Error) {
                errors << text;
                qWarning().noquote() << "game error:" << text;   // shows up next to the failure
            }
        });
    }
    ~LogRecorder() { QObject::disconnect(m_conn); }

    // Lines a test script printed as print("T name", ...), keyed by name, the
    // rest of the line as the value (tab separated, as print writes it).
    QString tagged(const QString& name) const
    {
        const QString prefix = "T " + name + "\t";
        for (const QString& l : lines)
            if (l.startsWith(prefix))
                return l.mid(prefix.size());
        return QStringLiteral("<no \"T %1\" line>").arg(name);
    }

    QStringList lines, errors;

private:
    QMetaObject::Connection m_conn;
};

// Loads and starts a project with manual stepping.
inline bool startProject(GameSession& session, const QString& dir)
{
    Project p;
    QString error;
    if (!Project::loadFromFolder(dir, &p, &error)) {
        qWarning() << error;
        return false;
    }
    session.setManualStepping(true);
    qputenv("LUMEN_NO_AUDIO", "1");   // tests never make a sound
    return session.start(p);
}

// Runs the game for `seconds` of game time in 1/60 s frames.
inline void run(GameSession& session, double seconds)
{
    const int frames = int(std::lround(seconds * 60));
    for (int i = 0; i < frames && session.isRunning(); ++i)
        session.advance(1.0 / 60.0);
}

// Numbers in a "key=value" style line: value("x=12 bump=0.5", "bump") == 0.5.
inline double value(const QString& line, const QString& key)
{
    const QRegularExpression re(QRegularExpression::escape(key) + R"(=(-?[\d.]+))");
    const auto m = re.match(line);
    return m.hasMatch() ? m.captured(1).toDouble() : NAN;
}

} // namespace lumen::test
