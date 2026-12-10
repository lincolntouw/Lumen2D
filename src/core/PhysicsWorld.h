#pragma once
// PhysicsWorld: the bridge between Lumen2D entities and Box2D.
//
// Entities stay the source of truth: scripts and the scene editor only ever
// touch Entity fields (x, y, rotation, vx, physics, mass, ...). Every frame,
// step() mirrors those fields onto Box2D bodies (creating, changing or
// destroying bodies as needed), steps the simulation, and writes positions,
// rotation and velocities back to the entities.
//
// Which entities get a body:
//   physics (not anchored)   dynamic: gravity, collisions, forces, rotation
//   anchored                 kinematic: moves only by its own velocity
//   solid (not physics)      static: walls and floors
//   anything else            no body (the physics doesn't see it)
//
// Collision rule (Box2D filter bits): solid shapes collide with everything;
// non-solid physics bodies collide with solid ones but pass through each other.
//
// Units are pixels throughout: Box2D is told 50 pixels make a metre, so it
// stays well tuned for objects from a few pixels to a few screens big.
// Angles are degrees, clockwise (y points down), like Entity::rotation.

#include "core/GameWorld.h"

#include <QPointF>
#include <QString>

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <vector>

namespace lumen {

class PhysicsWorld
{
public:
    PhysicsWorld();
    ~PhysicsWorld();
    PhysicsWorld(const PhysicsWorld&) = delete;
    PhysicsWorld& operator=(const PhysicsWorld&) = delete;

    // Mirror entities -> bodies, simulate dt seconds, write the results back.
    void step(GameWorld& world, double dt);
    // Drawing between fixed steps: sets each moving body's Entity::drawOffset
    // so it's drawn `alpha` (0..1) of the way from its previous step to its
    // last one. Bodies a script moved since are drawn where they are.
    void interpolate(GameWorld& world, double alpha);
    // applyForce / applyTorque are "for this frame". They're collected (force x
    // frame time) and spread evenly over the physics steps that follow, so the
    // push is the same at any frame rate: GameSession says how long the coming
    // steps of this frame are (setFrameTime / setStepSpan) and clears them after.
    void setFrameTime(double dt) { m_frameTime = dt; }
    void setStepSpan(double seconds) { m_stepSpan = seconds; }
    void clearPendingForces() { m_pending.clear(); }
    // Just the first part: bodies for new / changed entities (raycasts use it).
    void sync(GameWorld& world);

    // Raycasts against physics bodies (solid, physics or anchored entities;
    // sensors only if asked). One-way platforms only stop rays coming from above.
    struct RayOptions
    {
        bool all = false;          // every hit along the ray, nearest first; else just the nearest
        bool sensors = false;      // also hit sensor entities
        std::set<int> ignore;      // entity ids to pass through
    };
    struct RayHit
    {
        int entity = 0;
        QPointF point;             // where, in world pixels
        QPointF normal;            // the surface's direction at that point (unit length)
        double fraction = 0;       // 0 = at the start, 1 = at the end
        double distance = 0;       // pixels from the start
    };
    std::vector<RayHit> raycast(GameWorld& world, QPointF from, QPointF to, const RayOptions& options);

    // A collision that started this step, faster than a light touch.
    // Kinematic character movement (entity:move): moves the entity by `delta`
    // pixels, sliding along solid things instead of going into them, like a
    // player walking along a wall. The entity is treated as a capsule (a box
    // with round ends) fitted to its hitbox; it needs no physics of its own.
    // Solid entities (and one-way platforms, from above) block it; sensors,
    // non-solid bodies and the entity itself don't.
    struct MoveResult
    {
        QPointF moved;            // how far it actually went
        bool hit = false;         // something blocked part of the move
        bool floor = false;       // ... from below (a surface facing up): standing on it
        bool ceiling = false;     // ... from above
        bool wall = false;        // ... from the side
        QPointF normal;           // the last blocking surface's direction (unit), or 0,0
        int other = 0;            // the entity it ran into last
    };
    MoveResult move(GameWorld& world, int id, QPointF delta);

    struct Hit
    {
        int a = 0, b = 0;        // entity ids
        QPointF point;           // where, in world pixels
        QPointF normal;          // unit vector pointing from a towards b
        double speed = 0;        // how fast they approached, pixels/second
    };
    std::vector<Hit> takeHits();

    // A body started (enter) or stopped (exit) overlapping a sensor entity
    // this step. Only bodies count: entities that are solid, physics or anchored.
    struct SensorEvent
    {
        int sensor = 0, visitor = 0;   // entity ids
        bool enter = true;
    };
    std::vector<SensorEvent> takeSensorEvents();

    // Forces. These make sure the entity has a body first; false (with an
    // error message) if it can't have one. Points are in world pixels; no
    // point = the centre.
    bool applyForce(GameWorld& world, int id, QPointF force, std::optional<QPointF> at, QString* error);
    bool applyImpulse(GameWorld& world, int id, QPointF impulse, std::optional<QPointF> at, QString* error);
    bool applyTorque(GameWorld& world, int id, double torque, QString* error);

    // Joints. `b` = 0 means "the world" (a fixed point in space).
    enum class JointKind { Hinge, Rope, Spring, Weld };
    struct JointOptions
    {
        QPointF anchorA, anchorB;        // world points (hinge: both = the pivot)
        std::optional<double> length;    // rope/spring; default: current distance
        double stiffness = 4;            // spring: oscillations per second
        double damping = 0.3;            // spring: 0 = bouncy, 1 = no bounce
        std::optional<double> motorSpeed;   // hinge, degrees/second
        std::optional<double> maxTorque;    // hinge motor strength
        std::optional<double> minAngle, maxAngle;   // hinge limits, degrees
        bool collide = false;            // can the two connected entities collide?
        QString name;                    // for Joint.find / the Live Explorer ("" = none)
    };
    int createJoint(GameWorld& world, JointKind kind, int a, int b, const JointOptions& options, QString* error);
    bool jointAlive(int joint) const;
    void destroyJoint(int joint);
    JointKind jointKind(int joint) const;
    double jointAngle(int joint) const;            // hinge: degrees from the start
    double jointMotorSpeed(int joint) const;       // hinge
    void setJointMotorSpeed(int joint, double degreesPerSecond);
    double jointLength(int joint) const;           // rope / spring
    void setJointLength(int joint, double length);

    // For the debug overlay (demo builds, Ctrl+3).
    // Every joint still working (both entities alive, with bodies), in the
    // order they were made: for the Live Explorer.
    struct JointInfo { int handle = 0; JointKind kind = JointKind::Weld; int a = 0, b = 0; QString name; };
    std::vector<JointInfo> listJoints() const;
    static const char* jointKindName(JointKind kind);   // "hinge", "rope"...
    static bool parseJointKind(const QString& name, JointKind* out);
    QString jointName(int joint) const;
    void setJointName(int joint, const QString& name);
    int findJoint(const QString& name) const;   // a working joint with this name, or 0

    struct DebugJoint { JointKind kind; QPointF a, b; };   // world anchor points
    std::vector<DebugJoint> debugJoints() const;

    // For the physics overlay (Ctrl+3): where bodies touch now, and the
    // rays scripts cast last frame.
    struct DebugContact { QPointF point, normal; double impulse = 0; };   // normal: unit, from the first body to the second
    std::vector<DebugContact> debugContacts() const;
    struct DebugRay { QPointF from, to; bool hit = false; QPointF point, normal; };
    const std::vector<DebugRay>& debugRays() const;
    int bodyState(int entityId) const;   // -1 = no body, 0 = asleep, 1 = awake

private:
    void writeBack(GameWorld& world);
    double m_frameTime = 1.0 / 60, m_stepSpan = 1.0 / 60;
    struct PendingForce { int id; QPointF value; std::optional<QPointF> at; bool torque; };   // value: force x seconds
    std::vector<PendingForce> m_pending;
    void applyPending(GameWorld& world);
    struct Impl;
    std::unique_ptr<Impl> d;
};

} // namespace lumen
