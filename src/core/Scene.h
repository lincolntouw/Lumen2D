#pragma once
// Scene: a list of entities saved as a .scene file (JSON), made in the
// editor's scene view. At runtime, world.loadScene("scenes/level1.scene")
// spawns them, and project.lumen's "scene" is loaded before the main script.
//
// File format (see docs/PROJECT_FORMAT.md):
//   { "lumen": 1, "entities": [ { "name": "Player", "x": 100, "y": 80, ... }, ... ],
//     "joints": [ { "kind": "hinge", "a": 0, "b": 3, "ax": 0, "ay": -20 }, ... ] }
// A joint's "a" / "b" are entity indices in file order (depth first, as the
// entities are written); no "b" = joined to the world.
// Missing properties use the Entity defaults from GameWorld.h. An entity's
// children are nested in its "children" array.
//
// In memory the hierarchy is flat: entities is in tree order (each parent
// before its children, siblings in file order), every entity has an id that is
// unique within the scene, and parent is another entity's id (0 = top level).

#include "core/GameWorld.h"
#include "core/PhysicsWorld.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <vector>

namespace lumen {

// A joint placed in the scene editor. Anchors are offsets from the entity's
// centre, so they move with it (b = 0: anchorB is a fixed world point).
struct SceneJoint
{
    int id = 0;                       // scene-local, for the editor's selection
    QString name = "Joint";
    PhysicsWorld::JointKind kind = PhysicsWorld::JointKind::Hinge;
    int a = 0, b = 0;                 // entity ids (b = 0: the world)
    QPointF anchorA;                  // hinge / weld: the pivot; rope / spring: where it holds a
    QPointF anchorB;                  // rope / spring: where it holds b (or the world point)
    double length = 0;                // rope / spring; 0 = the distance when it's made
    double stiffness = 4, damping = 0.3;   // spring
    bool motor = false;               // hinge
    double motorSpeed = 90, maxTorque = 0;  // degrees/second; 0 torque = unstoppable
    bool limit = false;               // hinge
    double minAngle = -45, maxAngle = 45;
    bool collide = false;

    bool twoPoints() const { return kind == PhysicsWorld::JointKind::Rope || kind == PhysicsWorld::JointKind::Spring; }
};

// What spawnScene made: world ids, and joint handles.
struct SpawnedScene
{
    std::vector<int> entities;
    std::vector<int> joints;
    QStringList errors;               // joints that couldn't be made, as messages
};

struct Scene
{
    std::vector<Entity> entities;   // tree order; ids are scene-local (spawning assigns new ones)
    std::vector<SceneJoint> joints;

    // Spawns the entities (with new ids, parents kept) and makes the joints.
    SpawnedScene spawnInto(GameWorld& world, PhysicsWorld& physics) const;

    // Joints: where the anchors are in the world, ids, and tidying.
    QPointF jointPointA(const SceneJoint& j) const;
    QPointF jointPointB(const SceneJoint& j) const;   // hinge / weld: same as A
    int nextJointId() const;
    int jointIndex(int id) const;     // -1 if none
    void dropBrokenJoints();          // joints whose entities are gone (normalize does this)

    static bool load(const QString& path, Scene* out, QString* error = nullptr);
    bool save(const QString& path, QString* error = nullptr) const;

    // One entity's own properties (no children).
    static QJsonObject toJson(const Entity& e);
    static Entity fromJson(const QJsonObject& o);

    // A list of entities as nested JSON ("children"), and back. Used for the
    // file and for copy/paste. fromJsonList gives new ids starting at firstId.
    static QJsonArray toJsonList(const std::vector<Entity>& treeOrdered);
    static std::vector<Entity> fromJsonList(const QJsonArray& list, int firstId = 1);

    int nextId() const;              // an id no entity here uses
    int indexOf(int id) const;       // -1 if none
    // Puts entities back in tree order and clears parents that don't exist
    // (or would loop). Call after moving entities around.
    void normalize();
};

} // namespace lumen
