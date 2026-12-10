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

namespace {

QPointF centreOf(const Entity& e) { return QPointF(e.x + e.w / 2, e.y + e.h / 2); }

// The ids in the order toJsonList writes them (depth first; missing parents = top level).
std::vector<int> writtenOrder(const std::vector<Entity>& all)
{
    std::set<int> ids;
    for (const Entity& e : all)
        ids.insert(e.id);
    std::vector<int> out;
    std::function<void(int)> visit = [&](int parent) {
        for (const Entity& e : all) {
            const int p = ids.count(e.parent) ? e.parent : 0;
            if (p == parent && e.id != parent) {
                out.push_back(e.id);
                visit(e.id);
            }
        }
    };
    visit(0);
    return out;
}

QJsonObject jointToJson(const SceneJoint& j, const std::map<int, int>& index)
{
    QJsonObject o;
    o["name"] = j.name;
    o["kind"] = PhysicsWorld::jointKindName(j.kind);
    o["a"] = index.at(j.a);
    if (j.b)
        o["b"] = index.at(j.b);
    o["ax"] = j.anchorA.x();
    o["ay"] = j.anchorA.y();
    if (j.twoPoints()) {
        o["bx"] = j.anchorB.x();
        o["by"] = j.anchorB.y();
        if (j.length > 0)
            o["length"] = j.length;
    }
    if (j.kind == PhysicsWorld::JointKind::Spring) {
        o["stiffness"] = j.stiffness;
        o["damping"] = j.damping;
    }
    if (j.kind == PhysicsWorld::JointKind::Hinge) {
        if (j.motor) {
            o["motorSpeed"] = j.motorSpeed;
            if (j.maxTorque > 0)
                o["maxTorque"] = j.maxTorque;
        }
        if (j.limit) {
            o["minAngle"] = j.minAngle;
            o["maxAngle"] = j.maxAngle;
        }
    }
    if (j.collide)
        o["collide"] = true;
    return o;
}

} // namespace

QPointF Scene::jointPointA(const SceneJoint& j) const
{
    const int i = indexOf(j.a);
    return (i < 0 ? QPointF() : centreOf(entities[size_t(i)])) + j.anchorA;
}

QPointF Scene::jointPointB(const SceneJoint& j) const
{
    if (!j.twoPoints())
        return jointPointA(j);
    if (!j.b)
        return j.anchorB;
    const int i = indexOf(j.b);
    return (i < 0 ? QPointF() : centreOf(entities[size_t(i)])) + j.anchorB;
}

int Scene::nextJointId() const
{
    int id = 0;
    for (const SceneJoint& j : joints)
        id = std::max(id, j.id);
    return id + 1;
}

int Scene::jointIndex(int id) const
{
    for (size_t i = 0; i < joints.size(); ++i)
        if (joints[i].id == id)
            return int(i);
    return -1;
}

void Scene::dropBrokenJoints()
{
    joints.erase(std::remove_if(joints.begin(), joints.end(), [this](const SceneJoint& j) {
        return indexOf(j.a) < 0 || (j.b && indexOf(j.b) < 0) || j.a == j.b;
    }), joints.end());
}

SpawnedScene Scene::spawnInto(GameWorld& world, PhysicsWorld& physics) const
{
    SpawnedScene out;
    // Tree order: a parent is always spawned before its children.
    std::map<int, int> worldId;   // scene id -> world id
    for (const Entity& props : entities) {
        Entity& e = world.spawn();
        const int id = e.id;
        worldId[props.id] = id;
        e = props;
        e.id = id;
        const auto parent = worldId.find(props.parent);
        e.parent = parent == worldId.end() ? 0 : parent->second;
        out.entities.push_back(id);
    }
    for (const SceneJoint& j : joints) {
        const auto a = worldId.find(j.a), b = worldId.find(j.b);
        if (a == worldId.end() || (j.b && b == worldId.end()))
            continue;
        PhysicsWorld::JointOptions o;
        o.name = j.name;
        o.collide = j.collide;
        o.anchorA = jointPointA(j);
        o.anchorB = jointPointB(j);
        if (j.twoPoints() && j.length > 0)
            o.length = j.length;
        o.stiffness = j.stiffness;
        o.damping = j.damping;
        if (j.kind == PhysicsWorld::JointKind::Hinge) {
            if (j.motor) {
                o.motorSpeed = j.motorSpeed;
                if (j.maxTorque > 0)
                    o.maxTorque = j.maxTorque;
            }
            if (j.limit) {
                o.minAngle = j.minAngle;
                o.maxAngle = j.maxAngle;
            }
        }
        QString error;
        const int handle = physics.createJoint(world, j.kind, a->second, j.b ? b->second : 0, o, &error);
        if (handle)
            out.joints.push_back(handle);
        else
            out.errors << QStringLiteral("Joint %1: %2").arg(j.name, error);
    }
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
    dropBrokenJoints();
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
    // Joints point at entities by file order: index i got id i + 1 above.
    out->joints.clear();
    const int count = int(out->entities.size());
    for (const QJsonValue& v : doc.object().value("joints").toArray()) {
        const QJsonObject o = v.toObject();
        SceneJoint j;
        j.id = int(out->joints.size()) + 1;
        j.name = o.value("name").toString(j.name);
        if (!PhysicsWorld::parseJointKind(o.value("kind").toString(), &j.kind))
            continue;
        const int a = o.value("a").toInt(-1);
        const int b = o.contains("b") ? o.value("b").toInt(-1) : -2;   // -2: the world
        if (a < 0 || a >= count || b == -1 || b >= count || a == b)
            continue;
        j.a = a + 1;
        j.b = b == -2 ? 0 : b + 1;
        j.anchorA = QPointF(o.value("ax").toDouble(), o.value("ay").toDouble());
        j.anchorB = QPointF(o.value("bx").toDouble(), o.value("by").toDouble());
        j.length = std::max(0.0, o.value("length").toDouble(0));
        j.stiffness = o.value("stiffness").toDouble(j.stiffness);
        j.damping = o.value("damping").toDouble(j.damping);
        j.motor = o.contains("motorSpeed");
        j.motorSpeed = o.value("motorSpeed").toDouble(j.motorSpeed);
        j.maxTorque = std::max(0.0, o.value("maxTorque").toDouble(0));
        j.limit = o.contains("minAngle") || o.contains("maxAngle");
        j.minAngle = o.value("minAngle").toDouble(j.minAngle);
        j.maxAngle = o.value("maxAngle").toDouble(j.maxAngle);
        j.collide = o.value("collide").toBool(false);
        out->joints.push_back(j);
    }
    return true;
}

bool Scene::save(const QString& path, QString* error) const
{
    QJsonObject root;
    root["lumen"] = 1;
    root["entities"] = toJsonList(entities);
    if (!joints.empty()) {
        std::map<int, int> index;   // entity id -> position in the file
        const std::vector<int> order = writtenOrder(entities);
        for (size_t i = 0; i < order.size(); ++i)
            index[order[i]] = int(i);
        QJsonArray list;
        for (const SceneJoint& j : joints)
            if (index.count(j.a) && (!j.b || index.count(j.b)))
                list.append(jointToJson(j, index));
        root["joints"] = list;
    }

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
