#include "PropertyProviders.h"

#include "core/Project.h"
#include "core/Scene.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImageReader>
#include <QLocale>
#include <QRegularExpression>

namespace lumen {

namespace {

using Provider = std::function<void(const QFileInfo&, const Project*, QList<PropertyGroup>&)>;

QString boolText(bool b) { return b ? "true" : "false"; }

bool samePath(const QString& a, const QString& b)
{
    return QDir::cleanPath(a).compare(QDir::cleanPath(b), Qt::CaseInsensitive) == 0;
}

QString relativeToProject(const QFileInfo& info, const Project* project)
{
    if (!project)
        return QDir::toNativeSeparators(info.absoluteFilePath());
    const QString rel = QDir(project->rootDir).relativeFilePath(info.absoluteFilePath());
    return rel == "." ? "(project root)" : rel;
}

// Loads project.lumen from `dir`, lets `edit` change it, saves it back.
bool editProject(const QString& dir, PropertyEditResult& r, const std::function<bool(Project&)>& edit)
{
    Project p;
    if (!Project::loadFromFolder(dir, &p, &r.error))
        return false;
    if (!edit(p))
        return false;
    if (!p.save(&r.error))
        return false;
    r.projectChanged = true;
    return true;
}

// ---- editable "File"/"Folder" rows --------------------------------------

PropertySetter renameSetter(const QFileInfo& info)
{
    const QString oldPath = info.absoluteFilePath();
    return [oldPath](const QString& value, PropertyEditResult& r) {
        const QString name = value.trimmed();
        static const QRegularExpression bad(R"([<>:"/\\|?*])");
        if (name.isEmpty() || name.contains(bad)) {
            r.error = "Names can't be empty or contain < > : \" / \\ | ? *";
            return false;
        }
        const QString newPath = QFileInfo(oldPath).dir().filePath(name);
        if (QFileInfo::exists(newPath) && !samePath(newPath, oldPath)) {
            r.error = "Something named '" + name + "' already exists here.";
            return false;
        }
        if (!QDir().rename(oldPath, newPath)) {
            r.error = "Could not rename (is the file open in another program?)";
            return false;
        }
        r.newPath = newPath;
        return true;
    };
}

PropertySetter readOnlySetter(const QFileInfo& info)
{
    const QString path = info.absoluteFilePath();
    return [path](const QString& value, PropertyEditResult& r) {
        QFile::Permissions perms = QFile::permissions(path);
        const QFile::Permissions write = QFile::WriteOwner | QFile::WriteUser;
        perms = value == "true" ? (perms & ~write) : (perms | write);
        if (!QFile::setPermissions(path, perms)) {
            r.error = "Could not change the read-only flag.";
            return false;
        }
        return true;
    };
}

// ---- per-extension providers -------------------------------------------

void projectGroup(const QString& dir, QList<PropertyGroup>& out)
{
    Project p;
    QString error;
    PropertyGroup g{"Project"};
    if (!Project::loadFromFolder(dir, &p, &error)) {
        g.add("Error", error);
        out.append(g);
        return;
    }

    g.addEditable("Name", p.name, PropertyRow::Text, [dir](const QString& v, PropertyEditResult& r) {
        if (v.trimmed().isEmpty()) { r.error = "The name can't be empty."; return false; }
        return editProject(dir, r, [&](Project& p) { p.name = v.trimmed(); return true; });
    });
    g.addPath("Main script", p.mainScript, {"luau", "lua"}, [dir](const QString& v, PropertyEditResult& r) {
        const QString rel = QDir::fromNativeSeparators(v.trimmed());
        if (!QFile::exists(QDir(dir).filePath(rel))) { r.error = "No such file: " + rel; return false; }
        return editProject(dir, r, [&](Project& p) { p.mainScript = rel; return true; });
    });
    g.addPath("Start scene", p.startScene, {"scene"}, [dir](const QString& v, PropertyEditResult& r) {
        const QString rel = QDir::fromNativeSeparators(v.trimmed());
        if (!rel.isEmpty() && !QFile::exists(QDir(dir).filePath(rel))) { r.error = "No such file: " + rel; return false; }
        return editProject(dir, r, [&](Project& p) { p.startScene = rel; return true; });
    });
    g.addPath("Icon", p.icon, {"png", "jpg", "jpeg", "bmp", "ico", "webp", "gif"},
              [dir](const QString& v, PropertyEditResult& r) {
        const QString rel = QDir::fromNativeSeparators(v.trimmed());
        if (!rel.isEmpty()) {
            const QString path = QDir(dir).filePath(rel);
            if (!QFile::exists(path)) { r.error = "No such file: " + rel; return false; }
            if (QImageReader(path).read().isNull()) { r.error = rel + " isn't an image Lumen2D can read."; return false; }
        }
        return editProject(dir, r, [&](Project& p) { p.icon = rel; return true; });
    }); // the built game's .exe and window icon
    PropertyRow& w = g.addEditable("Window width", QString::number(p.windowWidth), PropertyRow::Integer,
                                   [dir](const QString& v, PropertyEditResult& r) {
        return editProject(dir, r, [&](Project& p) { p.windowWidth = v.toInt(); return true; });
    });
    w.min = 64; w.max = 7680;
    PropertyRow& h = g.addEditable("Window height", QString::number(p.windowHeight), PropertyRow::Integer,
                                   [dir](const QString& v, PropertyEditResult& r) {
        return editProject(dir, r, [&](Project& p) { p.windowHeight = v.toInt(); return true; });
    });
    h.min = 64; h.max = 4320;
    g.addEditable("Background", p.background.name(), PropertyRow::Color, [dir](const QString& v, PropertyEditResult& r) {
        return editProject(dir, r, [&](Project& p) { p.background = QColor(v); return true; });
    });
    // Smooth edges and text, or crisp pixels (pixel art). Scripts: game.window.antialiasing.
    g.addEditable("Antialiasing", p.antialiasing ? "true" : "false", PropertyRow::Bool,
                  [dir](const QString& v, PropertyEditResult& r) {
        return editProject(dir, r, [&](Project& p) { p.antialiasing = v == "true"; return true; });
    });
    // Frames per second (physics stays at 60 Hz). Type any number, or pick one.
    g.addChoice("Frame rate (fps)", p.frameRate == 0 ? QString("Monitor") : QString::number(p.frameRate),
                {"30", "60", "120", "144", "240", "Monitor"}, [dir](const QString& v, PropertyEditResult& r) {
        const QString t = v.trimmed();
        int fps = 0;
        if (t.compare("Monitor", Qt::CaseInsensitive) != 0) {
            bool ok = false;
            fps = t.toInt(&ok);
            if (!ok || fps < 10 || fps > 1000) {
                r.error = "A frame rate from 10 to 1000, or Monitor (the screen's refresh rate)";
                return false;
            }
        }
        return editProject(dir, r, [&](Project& p) { p.frameRate = fps; return true; });
    }, true);
    // Top-down / 2.5D drawing: lower entities in front. Scripts: world.setYSort.
    g.addEditable("Y-sort (top-down / 2.5D)", p.ySort ? "true" : "false", PropertyRow::Bool,
                  [dir](const QString& v, PropertyEditResult& r) {
        return editProject(dir, r, [&](Project& p) { p.ySort = v == "true"; return true; });
    });
    // Clean-up of bodies that fell out of the level. The height shows once it's on.
    g.addEditable("Destroy fallen entities", p.destroyFallen ? "true" : "false", PropertyRow::Bool,
                  [dir](const QString& v, PropertyEditResult& r) {
        return editProject(dir, r, [&](Project& p) { p.destroyFallen = v == "true"; return true; });
    });
    if (p.destroyFallen)
        g.addEditable("Fallen destroy height", QString::number(p.fallenHeight), PropertyRow::Number,
                      [dir](const QString& v, PropertyEditResult& r) {
            bool ok = false;
            const double y = v.toDouble(&ok);
            if (!ok) {
                r.error = "Not a number: " + v;
                return false;
            }
            return editProject(dir, r, [&](Project& p) { p.fallenHeight = y; return true; });
        });
    if (!p.hasProjectFile())
        g.add("Note", "Editing creates project.lumen");
    out.append(g);
}

void scriptProvider(const QFileInfo& info, const Project* project, QList<PropertyGroup>& out)
{
    QFile f(info.absoluteFilePath());
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return;
    const QString src = QString::fromUtf8(f.readAll());
    static const QRegularExpression fnRe(R"(\bfunction\b)");

    PropertyGroup g{"Script"};
    g.add("Language", "Luau");
    g.add("Lines", QString::number(src.count('\n') + (src.isEmpty() || src.endsWith('\n') ? 0 : 1)));
    g.add("Characters", QString::number(src.size()));
    g.add("Functions", QString::number(src.count(fnRe)));
    if (project) {
        const QString rel = relativeToProject(info, project);
        const QString root = project->rootDir;
        g.addEditable("Main script", boolText(rel == project->mainScript), PropertyRow::Bool,
                      [root, rel](const QString& v, PropertyEditResult& r) {
            if (v != "true") {
                r.error = "To change the main script, tick \"Main script\" on another script.";
                return false;
            }
            return editProject(root, r, [&](Project& p) { p.mainScript = rel; return true; });
        });
    }
    out.append(g);
}

void sceneProvider(const QFileInfo& info, const Project* project, QList<PropertyGroup>& out)
{
    Scene scene;
    PropertyGroup g{"Scene"};
    g.add("Entities", Scene::load(info.absoluteFilePath(), &scene) ? QString::number(scene.entities.size()) : "?");
    if (project) {
        const QString rel = relativeToProject(info, project);
        const QString root = project->rootDir;
        g.add("Use in a script", QStringLiteral("world.loadScene(\"%1\")").arg(rel));
        g.addEditable("Start scene", boolText(rel == project->startScene), PropertyRow::Bool,
                      [root, rel](const QString& v, PropertyEditResult& r) {
            // Ticked: loaded automatically before the main script runs.
            return editProject(root, r, [&](Project& p) { p.startScene = v == "true" ? rel : QString(); return true; });
        });
    }
    out.append(g);
}

void imageProvider(const QFileInfo& info, const Project*, QList<PropertyGroup>& out)
{
    QImageReader reader(info.absoluteFilePath());
    const QSize size = reader.size();
    PropertyGroup g{"Image"};
    g.add("Format", QString::fromLatin1(reader.format()).toUpper());
    g.add("Width", size.isValid() ? QString::number(size.width()) + " px" : "?");
    g.add("Height", size.isValid() ? QString::number(size.height()) + " px" : "?");
    out.append(g);
}

void projectFileProvider(const QFileInfo& info, const Project*, QList<PropertyGroup>& out)
{
    projectGroup(info.absolutePath(), out);
}

// Register providers here: extension (lower-case, no dot) -> provider.
const QHash<QString, Provider>& providers()
{
    static const QHash<QString, Provider> map = {
        {"luau", scriptProvider},
        {"scene", sceneProvider},
        {"lua", scriptProvider},
        {"png", imageProvider},
        {"jpg", imageProvider},
        {"jpeg", imageProvider},
        {"bmp", imageProvider},
        {"gif", imageProvider},
        {"lumen", projectFileProvider},
    };
    return map;
}

} // namespace

QList<PropertyGroup> propertiesFor(const QString& path, const Project* project)
{
    QList<PropertyGroup> out;
    const QFileInfo info(path);
    if (!info.exists())
        return out;

    const bool isProjectRoot = project && info.isDir() && samePath(path, project->rootDir);
    const QLocale locale;
    PropertyGroup general{info.isDir() ? "Folder" : "File"};
    const QString name = info.fileName().isEmpty() ? info.absoluteFilePath() : info.fileName();
    if (isProjectRoot)
        general.add("Name", name);   // renaming the open project folder isn't supported
    else
        general.addEditable("Name", name, PropertyRow::Text, renameSetter(info));
    general.add("Path", relativeToProject(info, project));

    if (info.isDir()) {
        const QDir dir(path);
        general.add("Files", QString::number(dir.entryList(QDir::Files).size()));
        general.add("Folders", QString::number(dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot).size()));
    } else {
        general.add("Type", info.suffix().isEmpty() ? "File" : "." + info.suffix().toLower());
        general.add("Size", locale.formattedDataSize(info.size()));
    }
    general.add("Modified", locale.toString(info.lastModified(), QLocale::ShortFormat));
    general.add("Created", locale.toString(info.birthTime(), QLocale::ShortFormat));
    if (info.isFile())
        general.addEditable("Read-only", boolText(!info.isWritable()), PropertyRow::Bool, readOnlySetter(info));
    out.append(general);

    // Selecting the project folder shows (editable) project settings.
    if (isProjectRoot)
        projectGroup(path, out);

    if (info.isFile()) {
        const auto& map = providers();
        auto it = map.constFind(info.suffix().toLower());
        if (it != map.constEnd())
            (*it)(info, project, out);
    }
    return out;
}

} // namespace lumen
