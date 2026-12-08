#include "core/Scene.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>

#include <algorithm>
#include <functional>
#include <set>

namespace lumen {

QJsonObject Scene::toJson(const Entity& e)
{
    // Only write what differs from the defaults: keeps files short and readable.
    const Entity d;
    QJsonObject o;
    o["name"] = e.name;
    o["x"] = e.x;
    o["y"] = e.y;
    if (e.w != d.w) o["w"] = e.w;
    if (e.h != d.h) o["h"] = e.h;
    if (e.rotation != d.rotation) o["rotation"] = e.rotation;
    if (e.color != d.color)
        o["color"] = e.color.alpha() == 255 ? e.color.name() : e.color.name(QColor::HexArgb);
    if (!e.image.isEmpty()) o["image"] = e.image;
    if (!e.text.isEmpty()) o["text"] = e.text;
    if (!e.font.isEmpty()) o["font"] = e.font;
    if (e.textSize != d.textSize) o["textSize"] = e.textSize;
    if (e.textColor != d.textColor)
        o["textColor"] = e.textColor.alpha() == 255 ? e.textColor.name() : e.textColor.name(QColor::HexArgb);
    if (e.bold) o["bold"] = true;
    if (e.italic) o["italic"] = true;
    if (e.underline) o["underline"] = true;
    if (e.textScaled) o["textScaled"] = true;
    if (e.textWrap != d.textWrap) o["textWrap"] = e.textWrap;
    if (e.textXAlign != d.textXAlign) o["textXAlign"] = textAlignName(e.textXAlign, true);
    if (e.textYAlign != d.textYAlign) o["textYAlign"] = textAlignName(e.textYAlign, false);
    if (e.visible != d.visible) o["visible"] = e.visible;
    if (e.z != d.z) o["z"] = e.z;
    if (e.solid != d.solid) o["solid"] = e.solid;
    if (e.physics != d.physics) o["physics"] = e.physics;
    if (e.gravityScale != d.gravityScale) o["gravityScale"] = e.gravityScale;
    if (e.anchored != d.anchored) o["anchored"] = e.anchored;
    if (e.mass != d.mass) o["mass"] = e.mass;
    if (e.friction != d.friction) o["friction"] = e.friction;
    if (e.bounciness != d.bounciness) o["bounciness"] = e.bounciness;
    if (e.lockRotation != d.lockRotation) o["lockRotation"] = e.lockRotation;
    if (e.folder) o["folder"] = true;
    return o;
}

Entity Scene::fromJson(const QJsonObject& o)
{
    Entity e;
    e.name = o.value("name").toString(e.name);
    e.x = o.value("x").toDouble(e.x);
    e.y = o.value("y").toDouble(e.y);
    e.w = o.value("w").toDouble(e.w);
    e.h = o.value("h").toDouble(e.h);
    e.rotation = o.value("rotation").toDouble(e.rotation);
    if (o.contains("color")) {
        const QColor c(o.value("color").toString());
        if (c.isValid()) e.color = c;
    }
    e.image = o.value("image").toString();
    e.text = o.value("text").toString();
    e.font = o.value("font").toString();
    if (const double s = o.value("textSize").toDouble(e.textSize); s > 0)
        e.textSize = s;
    if (o.contains("textColor")) {
        const QColor c(o.value("textColor").toString());
        if (c.isValid()) e.textColor = c;
    }
    e.bold = o.value("bold").toBool(false);
    e.italic = o.value("italic").toBool(false);
    e.underline = o.value("underline").toBool(false);
    e.textScaled = o.value("textScaled").toBool(false);
    e.textWrap = o.value("textWrap").toBool(e.textWrap);
    parseTextAlign(o.value("textXAlign").toString(), true, &e.textXAlign);    // unknown: keeps the default
    parseTextAlign(o.value("textYAlign").toString(), false, &e.textYAlign);
    e.visible = o.value("visible").toBool(e.visible);
    e.z = o.value("z").toInt(e.z);
    e.solid = o.value("solid").toBool(e.solid);
    e.physics = o.value("physics").toBool(e.physics);
    e.gravityScale = o.value("gravityScale").toDouble(e.gravityScale);
    e.anchored = o.value("anchored").toBool(e.anchored);
    e.friction = std::max(0.0, o.value("friction").toDouble(e.friction));
    e.bounciness = std::max(0.0, o.value("bounciness").toDouble(e.bounciness));
    e.lockRotation = o.value("lockRotation").toBool(e.lockRotation);
    if (const double m = o.value("mass").toDouble(e.mass); m > 0)
        e.mass = m;
    e.folder = o.value("folder").toBool(false);
    return e;
}

namespace {

void appendTree(const QJsonArray& list, int parent, int& nextId, std::vector<Entity>& out)
{
    for (const QJsonValue& v : list) {
        const QJsonObject o = v.toObject();
        Entity e = Scene::fromJson(o);
        e.id = nextId++;
        e.parent = parent;
        out.push_back(e);
        appendTree(o.value("children").toArray(), e.id, nextId, out);
    }
}

QJsonArray childrenJson(const std::vector<Entity>& all, int parent)
{
    QJsonArray list;
    for (const Entity& e : all) {
        if (e.parent != parent)
            continue;
        QJsonObject o = Scene::toJson(e);
        const QJsonArray kids = childrenJson(all, e.id);
        if (!kids.isEmpty())
            o["children"] = kids;
        list.append(o);
    }
    return list;
}

} // namespace

QJsonArray Scene::toJsonList(const std::vector<Entity>& entities)
{
    // Entities whose parent isn't in the list count as top level.
    std::vector<Entity> copy = entities;
    for (Entity& e : copy) {
        const bool parentHere = std::any_of(copy.begin(), copy.end(), [&](const Entity& p) { return p.id == e.parent; });
        if (!parentHere)
            e.parent = 0;
    }
    return childrenJson(copy, 0);
}

std::vector<Entity> Scene::fromJsonList(const QJsonArray& list, int firstId)
{
    std::vector<Entity> out;
    int next = std::max(1, firstId);
    appendTree(list, 0, next, out);
    return out;
}

int Scene::nextId() const
{
    int id = 0;
    for (const Entity& e : entities)
        id = std::max(id, e.id);
    return id + 1;
}

int Scene::indexOf(int id) const
{
    for (size_t i = 0; i < entities.size(); ++i)
        if (entities[i].id == id)
            return int(i);
    return -1;
}

void Scene::normalize()
{
    // Unique ids first (0 or duplicates get new ones).
    std::set<int> seen;
    int next = nextId();
    for (Entity& e : entities)
        if (e.id <= 0 || !seen.insert(e.id).second)
            e.id = next++;
    // Parents that are missing, or that would make a loop, become top level.
    auto parentOf = [this](int id) { const int i = indexOf(id); return i < 0 ? 0 : entities[size_t(i)].parent; };
    for (Entity& e : entities) {
        if (e.parent && indexOf(e.parent) < 0)
            e.parent = 0;
        int p = e.parent;
        for (size_t guard = 0; p && guard <= entities.size(); ++guard) {
            if (p == e.id) { e.parent = 0; break; }
            p = parentOf(p);
        }
    }
    // Tree order: each parent, then its children, keeping sibling order.
    std::vector<Entity> ordered;
    ordered.reserve(entities.size());
    std::function<void(int)> visit = [&](int parent) {
        for (const Entity& e : entities)
            if (e.parent == parent) {
                ordered.push_back(e);
                visit(e.id);
            }
    };
    visit(0);
    entities = std::move(ordered);
}

bool Scene::load(const QString& path, Scene* out, QString* error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = "Cannot open " + path;
        return false;
    }
    const QByteArray data = f.readAll();
    out->entities.clear();
    if (data.trimmed().isEmpty())
        return true;   // a brand-new empty file is an empty scene

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
    if (!doc.isObject()) {
        if (error) *error = QStringLiteral("%1 is not a valid scene: %2").arg(path, parseError.errorString());
        return false;
    }
    out->entities = fromJsonList(doc.object().value("entities").toArray());
    return true;
}

bool Scene::save(const QString& path, QString* error) const
{
    QJsonObject root;
    root["lumen"] = 1;
    root["entities"] = toJsonList(entities);

    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        if (error) *error = "Cannot write " + path;
        return false;
    }
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!f.commit()) {
        if (error) *error = "Cannot save " + path;
        return false;
    }
    return true;
}

} // namespace lumen
