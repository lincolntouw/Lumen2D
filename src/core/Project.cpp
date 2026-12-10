#include "core/Project.h"

#include <algorithm>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace lumen {

bool Project::loadFromFolder(const QString& dir, Project* out, QString* error)
{
    Project p;
    p.rootDir = QDir(dir).absolutePath();
    p.name = QFileInfo(p.rootDir).fileName();

    QFile file(p.projectFilePath());
    if (!file.exists()) {
        *out = p;           // plain folder: defaults are fine
        return true;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("Cannot read %1").arg(file.fileName());
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (!doc.isObject()) {
        if (error) *error = QStringLiteral("%1 is not valid JSON: %2")
                                .arg(file.fileName(), parseError.errorString());
        return false;
    }

    const QJsonObject o = doc.object();
    p.name = o.value("name").toString(p.name);
    p.mainScript = o.value("main").toString(p.mainScript);
    p.startScene = o.value("scene").toString();
    p.icon = o.value("icon").toString();
    const QJsonObject window = o.value("window").toObject();
    p.windowWidth = window.value("width").toInt(p.windowWidth);
    p.windowHeight = window.value("height").toInt(p.windowHeight);
    const QColor bg(o.value("background").toString());
    if (bg.isValid())
        p.background = bg;
    p.antialiasing = o.value("antialiasing").toBool(true);
    p.destroyFallen = o.value("destroyFallen").toBool(false);
    p.fallenHeight = o.value("fallenHeight").toDouble(p.fallenHeight);
    p.ySort = o.value("ySort").toBool(false);
    p.frameRate = std::clamp(o.value("frameRate").toInt(60), 0, 1000);
    if (p.frameRate > 0 && p.frameRate < 10)
        p.frameRate = 10;

    *out = p;
    return true;
}

bool Project::save(QString* error) const
{
    QJsonObject window;
    window["width"] = windowWidth;
    window["height"] = windowHeight;

    QJsonObject o;
    o["lumen"] = FormatVersion;
    o["name"] = name;
    o["main"] = mainScript;
    if (!startScene.isEmpty())
        o["scene"] = startScene;
    if (!icon.isEmpty())
        o["icon"] = icon;
    o["window"] = window;
    o["background"] = background.name();
    if (!antialiasing)
        o["antialiasing"] = false;
    if (destroyFallen)
        o["destroyFallen"] = true;
    if (destroyFallen || fallenHeight != Project().fallenHeight)
        o["fallenHeight"] = fallenHeight;
    if (ySort)
        o["ySort"] = true;
    if (frameRate != 60)
        o["frameRate"] = frameRate;

    QSaveFile file(projectFilePath());
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) *error = QStringLiteral("Cannot write %1").arg(file.fileName());
        return false;
    }
    file.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (error) *error = QStringLiteral("Cannot save %1").arg(file.fileName());
        return false;
    }
    return true;
}

bool Project::hasProjectFile() const
{
    return QFile::exists(projectFilePath());
}

QString Project::projectFilePath() const
{
    return QDir(rootDir).filePath(FileName);
}

QString Project::absolute(const QString& relativePath) const
{
    return QDir::cleanPath(QDir(rootDir).filePath(relativePath));
}

} // namespace lumen
