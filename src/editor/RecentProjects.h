#pragma once
// RecentProjects: the "Recent Projects" list on the landing page and in
// File > Recent Projects. Stored with QSettings (Windows registry).

#include <QStringList>

namespace lumen::recent {

QStringList list();                 // most recent first; missing folders are skipped
void add(const QString& projectDir);
void remove(const QString& projectDir);

} // namespace lumen::recent
