#include "core/EntityPropertyRows.h"

#include "core/EntityClass.h"
#include "core/GameWorld.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHash>

#include <cstring>

namespace lumen {

namespace {

// 120.50 -> "120.5", 3.00 -> "3": short, but never hides a real fraction.
QString shortNumber(double v)
{
    QString s = QString::number(v, 'f', 2);
    if (s.contains('.')) {
        while (s.endsWith('0')) s.chop(1);
        if (s.endsWith('.')) s.chop(1);
    }
    return s == "-0" ? "0" : s;
}

} // namespace

QStringList fontChoices(const QString& projectRoot)
{
    QStringList files;
    if (!projectRoot.isEmpty()) {
        const QDir root(projectRoot);
        QDirIterator it(root.absolutePath(), {"*.ttf", "*.otf", "*.ttc"}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString rel = root.relativeFilePath(it.next());
            if (!rel.startsWith("builds/") && !rel.startsWith('.') && !rel.contains("/."))
                files << rel;
        }
        files.sort(Qt::CaseInsensitive);
    }
    static const QStringList installed = [] {
        QStringList families;
        for (const QString& f : QFontDatabase::families())
            if (!QFontDatabase::isPrivateFamily(f) && !f.startsWith('@'))   // '@' = vertical CJK variants
                families << f;
        return families;
    }();
    return QStringList{"Default"} + files + installed;
}

QList<PropertyGroup> entityPropertyRows(const EntityRowsSource& src)
{
    using Apply = std::function<bool(Entity&, const QString&, PropertyEditResult&)>;
    auto setter = [&src](Apply apply) -> PropertySetter {
        auto edit = src.edit;
        return [edit, apply](const QString& value, PropertyEditResult& result) {
            return edit([&](Entity& e, PropertyEditResult& r) { return apply(e, value, r); }, result);
        };
    };
    // The value if all entities agree, else blank.
    auto value = [&src](const std::function<QString(const Entity&)>& get) {
        QString v;
        bool first = true;
        for (const Entity* e : src.entities) {
            const QString x = get(*e);
            if (first) { v = x; first = false; }
            else if (x != v) return QString();
        }
        return v;
    };
    const QString root = src.projectRoot;
    const bool many = src.entities.size() > 1;
    bool allFolders = !src.entities.isEmpty();
    for (const Entity* e : src.entities)
        allFolders = allFolders && e->folder;

    QList<PropertyGroup> groups;
    auto groupFor = [&](const QString& title) -> PropertyGroup& {
        for (PropertyGroup& g : groups)
            if (g.title == title)
                return g;
        groups.append({title, {}});
        return groups.last();
    };

    PropertyGroup& ident = groupFor(allFolders ? "Folder" : "Entity");
    if (many)
        ident.add("Editing", QStringLiteral("%1 entities (blank = they differ)").arg(src.entities.size()));
    PropertyRow& cls = ident.addChoice("Class", value([](const Entity& e) { return className(classOf(e)); }), classNames(),
                                       setter([](Entity& e, const QString& v, PropertyEditResult& r) {
        EntityClass c;
        if (!parseClass(v, &c)) { r.error = "Pick one of: " + classNames().join(", "); return false; }
        reclass(e, c);
        return true;
    }));
    Q_UNUSED(cls);

    for (const EntityProperty& prop : entityProperties()) {
        if (!prop.in(src.where))
            continue;
        const EntityProperty* p = &prop;
        const QString key = p->key;
        if (allFolders && key != "name")
            continue;   // a folder only has a name (and children)
        PropertyGroup& g = key == "name" ? ident : groupFor(p->group);
        const QString current = value([p, &src](const Entity& e) {
            return src.liveNumbers && p->type == EntityProperty::Number ? shortNumber(e.*(p->number)) : p->toText(e);
        });
        auto plain = setter([p](Entity& e, const QString& v, PropertyEditResult& r) {
            r.error = p->fromText(e, v);
            return r.error.isEmpty();
        });

        if (key == "name") {
            g.addEditable(p->label, current, PropertyRow::Text, setter([](Entity& e, const QString& v, PropertyEditResult& r) {
                if (v.trimmed().isEmpty()) { r.error = "The name can't be empty."; return false; }
                e.name = v.trimmed();
                return true;
            }));
        } else if (key == "image") {
            g.addPath(p->label, current, {"png", "jpg", "jpeg", "bmp", "gif", "svg"},
                      setter([root](Entity& e, const QString& v, PropertyEditResult& r) {
                if (!v.isEmpty() && !root.isEmpty() && !QFileInfo::exists(QDir(root).filePath(v))) {
                    r.error = "No such file in the project: " + v;
                    return false;
                }
                e.image = v;
                return true;
            }));
        } else if (key == "font") {
            g.addChoice(p->label, value([](const Entity& e) { return e.font.isEmpty() ? QString("Default") : e.font; }),
                        fontChoices(root), setter([root](Entity& e, const QString& v, PropertyEditResult& r) {
                const QString f = v.trimmed();
                if (f.isEmpty() || f.compare("Default", Qt::CaseInsensitive) == 0) { e.font.clear(); return true; }
                const QString lower = f.toLower();
                if ((lower.endsWith(".ttf") || lower.endsWith(".otf") || lower.endsWith(".ttc")) && !root.isEmpty()
                    && !QFileInfo::exists(QDir(root).filePath(f))) {
                    r.error = "No such font file in the project: " + f;
                    return false;
                }
                e.font = f;
                return true;
            }), true);
        } else if (p->type == EntityProperty::Shape) {
            g.addChoice(p->label, current, {"Box", "Circle", "Polygon"}, plain);
        } else if (p->type == EntityProperty::XAlign || p->type == EntityProperty::YAlign) {
            // Named like the script enums (Enum.XAlignment.Left); the file stores "left".
            const bool horizontal = p->type == EntityProperty::XAlign;
            QStringList names;
            for (int i = 0; i < 3; ++i)
                names << alignChoiceName(TextAlign(i), horizontal);
            g.addChoice(p->label, current, names, plain);
        } else {
            static const QHash<int, PropertyRow::Kind> kinds{
                {EntityProperty::Text, PropertyRow::Text}, {EntityProperty::Number, PropertyRow::Number},
                {EntityProperty::Integer, PropertyRow::Integer}, {EntityProperty::Bool, PropertyRow::Bool},
                {EntityProperty::Color, PropertyRow::Color}};
            PropertyRow& row = g.addEditable(p->label, current, kinds.value(p->type, PropertyRow::Text), plain);
            if (p->type == EntityProperty::Integer)
                row.min = p->limit == EntityProperty::Positive ? 1 : -100000;
        }

        if (key == "z" && !many && src.parentName)
            g.add("Parent", src.parentName(*src.entities.first()));
    }
    if (allFolders && !many && src.parentName)
        ident.add("Parent", src.parentName(*src.entities.first()));
    return groups;
}

} // namespace lumen
