#include "core/BuildInfo.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

namespace lumen {

BuildInfo BuildInfo::loadFromFolder(const QString& dir)
{
    BuildInfo info;
    QFile file(QDir(dir).filePath(FileName));
    if (!file.open(QIODevice::ReadOnly))
        return info;

    const QJsonObject o = QJsonDocument::fromJson(file.readAll()).object();
    info.demo = o.value("demo").toBool(false);
    info.engineVersion = o.value("engineVersion").toString(info.engineVersion);
    info.builtAt = o.value("builtAt").toString();
    return info;
}

bool BuildInfo::saveToFolder(const QString& dir, QString* error) const
{
    QJsonObject o;
    o["demo"] = demo;
    o["engineVersion"] = engineVersion;
    o["builtAt"] = builtAt;

    QFile file(QDir(dir).filePath(FileName));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) *error = QStringLiteral("Cannot write %1").arg(file.fileName());
        return false;
    }
    file.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
    return true;
}

} // namespace lumen
