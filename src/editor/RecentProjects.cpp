#include "RecentProjects.h"

#include <QDir>
#include <QSettings>

namespace lumen::recent {

namespace {
constexpr const char* Key = "recentProjects";
constexpr int MaxEntries = 12;

QString normalize(const QString& dir) { return QDir::cleanPath(QDir(dir).absolutePath()); }
} // namespace

QStringList list()
{
    QStringList out;
    for (const QString& dir : QSettings().value(Key).toStringList())
        if (QDir(dir).exists())
            out << dir;
    return out;
}

void add(const QString& projectDir)
{
    const QString dir = normalize(projectDir);
    QStringList all = QSettings().value(Key).toStringList();
    all.removeAll(dir);
    all.prepend(dir);
    while (all.size() > MaxEntries)
        all.removeLast();
    QSettings().setValue(Key, all);
}

void remove(const QString& projectDir)
{
    QStringList all = QSettings().value(Key).toStringList();
    all.removeAll(normalize(projectDir));
    QSettings().setValue(Key, all);
}

} // namespace lumen::recent
