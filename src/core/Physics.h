#pragma once
// Physics: overlap tests and area queries on entities' (rotated) boxes, for
// entity:overlaps, entity:overlapping, world.query and onTouch. They work on
// every entity, physics or not. The simulation itself (gravity, collisions,
// joints) is PhysicsWorld, on Box2D.

#include "core/GameWorld.h"

#include <QPolygonF>
#include <QRectF>
#include <vector>

namespace lumen::physics {

// The entity's outline in world coordinates (rotation applied), optionally
// grown by `inflate` pixels on every side.
QPolygonF shape(const Entity& e, double inflate = 0);

// True if the two entities' (rotated) boxes overlap. Boxes that only share an
// edge don't overlap unless `inflate` > 0.
bool overlaps(const Entity& a, const Entity& b, double inflate = 0);

// Entities overlapping the rectangle (or containing the point, if the rect is
// empty), topmost first.
std::vector<const Entity*> query(const GameWorld& world, const QRectF& area);

// Every entity overlapping `e` (not `e` itself), topmost first.
std::vector<const Entity*> overlapping(const GameWorld& world, const Entity& e, double inflate = 0);


} // namespace lumen::physics
