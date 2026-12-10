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
// grown by `inflate` pixels on every side. Circles are 32-sided polygons here.
QPolygonF shape(const Entity& e, double inflate = 0);

// The outline in the entity's own frame: centred on the box centre, not
// rotated. Box: 4 corners. Circle: `segments` points on radius min(w, h) / 2.
// Polygon: the convex hull of `points` (scaled to the box), or the box if
// they don't make a shape.
QPolygonF localOutline(const Entity& e, int circleSegments = 32);

// Polygon: the convex hull of the points in the entity's frame (as in
// localOutline), clockwise on screen; empty if they don't make a shape.
QPolygonF polygonHull(const Entity& e);

double circleRadius(const Entity& e);   // min(w, h) / 2

// Hitboxes (Entity::hitboxX...): the part of the box that collides.
bool hasHitbox(const Entity& e);          // anything but the whole box
QRectF hitboxRect(const Entity& e);       // in the world, not rotated
QPointF hitboxOffset(const Entity& e);    // its centre minus the box centre, in the entity's frame
// Like localOutline, for the hitbox (offset included): what collides.
QPolygonF hitboxOutline(const Entity& e, int circleSegments = 32);
double hitboxRadius(const Entity& e);     // circle: min(hitbox w, h) / 2

// True if the two entities' (rotated) hitboxes overlap. Boxes that only share an
// edge don't overlap unless `inflate` > 0.
bool overlaps(const Entity& a, const Entity& b, double inflate = 0);

// Entities overlapping the rectangle (or containing the point, if the rect is
// empty), topmost first.
std::vector<const Entity*> query(const GameWorld& world, const QRectF& area);

// Every entity overlapping `e` (not `e` itself), topmost first.
std::vector<const Entity*> overlapping(const GameWorld& world, const Entity& e, double inflate = 0);


} // namespace lumen::physics
