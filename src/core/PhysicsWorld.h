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

    // A collision that started this step, faster than a light touch.
    struct Hit
    {
        int a = 0, b = 0;        // entity ids
        QPointF point;           // where, in world pixels
        QPointF normal;          // unit vector pointing from a towards b
        double speed = 0;        // how fast they approached, pixels/second
    };
    std::vector<Hit> takeHits();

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
    struct DebugJoint { JointKind kind; QPointF a, b; };   // world anchor points
    std::vector<DebugJoint> debugJoints() const;
    int bodyState(int entityId) const;   // -1 = no body, 0 = asleep, 1 = awake

private:
    struct Impl;
    std::unique_ptr<Impl> d;
};

} // namespace lumen
