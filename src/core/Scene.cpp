#include "core/Scene.h"

#include "core/EntityProperties.h"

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
    QJsonObject o;
    for (const EntityProperty& p : entityProperties())
        if (p.in(EntityProperty::Saved) && (p.alwaysSaved || !p.isDefault(e)))
            o[p.key] = p.toJson(e);
    return o;
}

Entity Scene::fromJson(const QJsonObject& o)
{
    Entity e;
    for (const EntityProperty& p : entityProperties())
        if (p.in(EntityProperty::Saved))
            p.fromJson(e, o.value(p.key));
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
