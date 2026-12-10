#include "core/PhysicsWorld.h"

#include "core/Physics.h"

#include <box2d/box2d.h>

#include <QTransform>

#include <cfloat>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace lumen {
namespace {

constexpr float PixelsPerMeter = 50;
constexpr double Deg = 3.14159265358979323846 / 180.0;   // degrees -> radians
constexpr double DefaultFriction = 0.6;                    // Box2D's usual value = friction 1

// Filter bits: solid shapes hit everything, "ghosts" (non-solid physics
// bodies) only hit solid shapes.
constexpr uint64_t SolidBit = 1;
constexpr uint64_t GhostBit = 2;

enum class Kind { None, Static, Kinematic, Dynamic };

Kind kindOf(const Entity& e)
{
    if (e.folder || e.screenSpace || e.w <= 0 || e.h <= 0)
        return Kind::None;   // screen-space entities (HUD) aren't in the physics world
    if (e.anchored)
        return Kind::Kinematic;
    if (e.physics)
        return Kind::Dynamic;
    if (e.solid || e.sensor)
        return Kind::Static;   // a sensor always has a body, so Box2D can tell it what enters
    return Kind::None;
}

b2BodyType b2Type(Kind k)
{
    switch (k) {
    case Kind::Dynamic:   return b2_dynamicBody;
    case Kind::Kinematic: return b2_kinematicBody;
    default:              return b2_staticBody;
    }
}

b2Filter filterFor(bool solid)
{
    b2Filter f = b2DefaultFilter();
    f.categoryBits = solid ? SolidBit : GhostBit;
    f.maskBits = solid ? (SolidBit | GhostBit) : SolidBit;
    return f;
}

// Sensors see every body, solid or not (they never push anything anyway).
b2Filter filterFor(const Entity& e)
{
    if (e.sensor) {
        b2Filter f = b2DefaultFilter();
        f.categoryBits = SolidBit | GhostBit;   // Box2D checks both ways; sensors make no contacts anyway
        f.maskBits = SolidBit | GhostBit;
        return f;
    }
    return filterFor(e.solid);
}

// The body's outline as Box2D sees it.
struct ShapeGeometry
{
    enum { Box, Circle, Polygon } kind = Box;
    double area = 0;
    float radius = 0;            // Circle
    b2Vec2 centre{};             // Circle: in the body's frame (the hitbox's offset)
    b2Polygon polygon{};         // Box / Polygon
};

ShapeGeometry geometryOf(const Entity& e)
{
    ShapeGeometry g;
    const QPointF offset = physics::hitboxOffset(e);
    const double hw = std::max(0.0, e.hitboxW) * e.w, hh = std::max(0.0, e.hitboxH) * e.h;
    if (e.shape == EntityShape::Circle) {
        g.kind = ShapeGeometry::Circle;
        g.radius = float(std::max(0.5, physics::hitboxRadius(e)));
        g.centre = {float(offset.x()), float(offset.y())};
        g.area = 3.14159265358979323846 * g.radius * g.radius;
        return g;
    }
    if (e.shape == EntityShape::Polygon) {
        const QPolygonF hull = physics::hitboxOutline(e);
        if (!physics::polygonHull(e).isEmpty() && hull.size() >= 3 && hull.size() <= B2_MAX_POLYGON_VERTICES) {
            b2Vec2 pts[B2_MAX_POLYGON_VERTICES];
            for (int i = 0; i < hull.size(); ++i)
                pts[i] = {float(hull[i].x()), float(hull[i].y())};
            const b2Hull h = b2ComputeHull(pts, int(hull.size()));
            if (h.count >= 3) {
                g.kind = ShapeGeometry::Polygon;
                g.polygon = b2MakePolygon(&h, 0);
                double area = 0;
                for (int i = 0; i < h.count; ++i) {
                    const b2Vec2 a = h.points[i], b = h.points[(i + 1) % h.count];
                    area += double(a.x) * b.y - double(b.x) * a.y;
                }
                g.area = std::abs(area) / 2;
                return g;
            }
        }
    }
    g.polygon = b2MakeOffsetBox(float(std::max(0.5, hw / 2)), float(std::max(0.5, hh / 2)),
                                {float(offset.x()), float(offset.y())}, b2Rot_identity);
    g.area = hw * hh;
    return g;
}

float densityFor(const Entity& e) { return float(std::max(e.mass, 1e-6) / std::max(1e-6, geometryOf(e).area)); }
b2Vec2 centreOf(const Entity& e) { return {float(e.x + e.w / 2), float(e.y + e.h / 2)}; }
b2Vec2 vec(QPointF p) { return {float(p.x()), float(p.y())}; }

// The entity fields as they were last given to / read from Box2D. A field
// that differs from this was changed by a script (or the editor) since.
struct Synced
{
    Kind kind = Kind::None;
    double x = 0, y = 0, w = 0, h = 0, rotation = 0;
    double vx = 0, vy = 0, angularVelocity = 0;
    bool solid = false, lockRotation = false, oneWay = false, sensor = false;
    double drag = 0, hitboxX = 0, hitboxY = 0, hitboxW = 1, hitboxH = 1;
    EntityShape shape = EntityShape::Box;
    QList<QPointF> points;
    double mass = 1, friction = 1, bounciness = 0, gravityScale = 1;
    double groundVx = 0;   // velocity of the anchored body it stands on (vx is relative to it)
};

Synced snapshot(const Entity& e, double groundVx)
{
    Synced s;
    s.kind = kindOf(e);
    s.x = e.x; s.y = e.y; s.w = e.w; s.h = e.h; s.rotation = e.rotation;
    s.vx = e.vx; s.vy = e.vy; s.angularVelocity = e.angularVelocity;
    s.solid = e.solid; s.lockRotation = e.lockRotation; s.oneWay = e.oneWay; s.sensor = e.sensor;
    s.drag = e.drag; s.hitboxX = e.hitboxX; s.hitboxY = e.hitboxY; s.hitboxW = e.hitboxW; s.hitboxH = e.hitboxH;
    s.shape = e.shape; s.points = e.points;
    s.mass = e.mass; s.friction = e.friction; s.bounciness = e.bounciness; s.gravityScale = e.gravityScale;
    s.groundVx = groundVx;
    return s;
}

// Internal edges. A floor built from tiles is one flat surface to the player,
// but Box2D sees separate boxes. A body sliding along it sits a fraction of a
// pixel into the floor (Box2D's contact slop), so as its leading corner reaches
// the next tile, that tile's side face is the closest feature: Box2D makes a
// sideways contact there and the body stops dead at the seam (or, rising, the
// top face of a tile in a stacked wall holds it up).
//
// So each static, axis-aligned box keeps track of which stretches of its four
// faces are covered by a neighbouring static box (touching it or overlapping
// it). Those stretches are inside the solid area, never a real surface, and
// a contact whose every point lies on one is dropped (see preSolve).
enum Face { Left, Right, Top, Bottom };   // world directions (-x, +x, -y, +y)

struct Edges
{
    bool aligned = false;   // static, and rotated by a multiple of 90 degrees
    b2AABB box{};           // its world bounds, while aligned
    std::vector<std::pair<float, float>> covered[4];   // per Face: [from, to] along it
};

struct Body
{
    b2BodyId body = b2_nullBodyId;
    b2ShapeId shape = b2_nullShapeId;
    Synced last;
    Edges edges;
    double prevX = 0, prevY = 0, prevRotation = 0;   // before the last step (drawing in between)
};

constexpr float EdgeEpsilon = 0.1f;    // pixels: boxes this close count as touching
constexpr float EdgeTolerance = 1.0f;  // pixels: contact points this close to a covered stretch are on it

b2AABB grown(b2AABB box, float by) { return {{box.lowerBound.x - by, box.lowerBound.y - by}, {box.upperBound.x + by, box.upperBound.y + by}}; }

// ---- one-way platforms
// A one-way platform is solid only from its top side ("up" turns with the
// platform). A body counts as coming from above if its lowest point is no
// lower than the platform's top (with a little slack for resting contact) at
// the start of the step; a body jumping up through it never is, so it passes.
constexpr float OneWaySlack = 1.5f;   // pixels

// The furthest point of a shape along `dir`, in world space.
float extent(b2ShapeId shape, b2Vec2 dir)
{
    const b2Transform xf = b2Body_GetTransform(b2Shape_GetBody(shape));
    if (b2Shape_GetType(shape) == b2_circleShape) {
        const b2Circle c = b2Shape_GetCircle(shape);
        return b2Dot(b2TransformPoint(xf, c.center), dir) + c.radius;
    }
    const b2Polygon poly = b2Shape_GetPolygon(shape);
    float best = -1e30f;
    for (int i = 0; i < poly.count; ++i)
        best = std::max(best, b2Dot(b2TransformPoint(xf, poly.vertices[i]), dir));
    return best + poly.radius;
}

b2Vec2 upOf(b2ShapeId platform) { return b2RotateVector(b2Body_GetRotation(b2Shape_GetBody(platform)), {0, -1}); }

// May `other` stand on (collide with) one-way `platform`?
bool oneWayAllows(b2ShapeId platform, b2ShapeId other)
{
    const b2Vec2 up = upOf(platform);
    const float top = extent(platform, up);
    const float bottom = -extent(other, b2Neg(up));
    return bottom >= top - OneWaySlack;
}

// Contact between two shapes at the given transforms; the normal points from a to b.
b2Manifold collideShapes(b2ShapeId a, b2Transform xa, b2ShapeId b, b2Transform xb)
{
    const bool circleA = b2Shape_GetType(a) == b2_circleShape, circleB = b2Shape_GetType(b) == b2_circleShape;
    if (!circleA && !circleB) {
        const b2Polygon pa = b2Shape_GetPolygon(a), pb = b2Shape_GetPolygon(b);
        return b2CollidePolygons(&pa, xa, &pb, xb);
    }
    if (circleA && circleB) {
        const b2Circle ca = b2Shape_GetCircle(a), cb = b2Shape_GetCircle(b);
        return b2CollideCircles(&ca, xa, &cb, xb);
    }
    if (!circleA) {
        const b2Polygon pa = b2Shape_GetPolygon(a);
        const b2Circle cb = b2Shape_GetCircle(b);
        return b2CollidePolygonAndCircle(&pa, xa, &cb, xb);
    }
    const b2Polygon pb = b2Shape_GetPolygon(b);
    const b2Circle ca = b2Shape_GetCircle(a);
    b2Manifold m = b2CollidePolygonAndCircle(&pb, xb, &ca, xa);
    m.normal = b2Neg(m.normal);
    return m;
}

bool isShapeKind(b2ShapeId s) { const b2ShapeType t = b2Shape_GetType(s); return t == b2_polygonShape || t == b2_circleShape; }

// A cast proxy for a body's shape at transform xf.
b2ShapeProxy proxyOf(b2ShapeId s, b2Transform xf)
{
    if (b2Shape_GetType(s) == b2_circleShape) {
        const b2Circle c = b2Shape_GetCircle(s);
        return b2MakeOffsetProxy(&c.center, 1, c.radius, xf.p, xf.q);
    }
    const b2Polygon poly = b2Shape_GetPolygon(s);
    return b2MakeOffsetProxy(poly.vertices, poly.count, poly.radius, xf.p, xf.q);
}

// Called by Box2D for every contact before it's solved (single-threaded here:
// the world has no task system). Returns false to drop the contact.
bool preSolve(b2ShapeId shapeA, b2ShapeId shapeB, b2Manifold* m, void*)
{
    if (m->pointCount == 0)
        return true;
    const auto* a = static_cast<const Body*>(b2Shape_GetUserData(shapeA));
    const auto* b = static_cast<const Body*>(b2Shape_GetUserData(shapeB));
    if (a && a->last.oneWay && (b2Dot(m->normal, upOf(shapeA)) < 0.5f || !oneWayAllows(shapeA, shapeB)))
        return false;
    if (b && b->last.oneWay && (b2Dot(b2Neg(m->normal), upOf(shapeB)) < 0.5f || !oneWayAllows(shapeB, shapeA)))
        return false;
    const Body* tile = nullptr;
    b2Vec2 out{};   // the normal, pointing out of the tile
    if (a && a->edges.aligned) {
        tile = a;
        out = m->normal;   // points A -> B
    } else if (b && b->edges.aligned) {
        tile = b;
        out = b2Neg(m->normal);
    } else {
        return true;
    }
    constexpr float Axis = 0.95f;   // only (nearly) face-on contacts; corners keep their normal
    Face face;
    if (out.x < -Axis) face = Left;
    else if (out.x > Axis) face = Right;
    else if (out.y < -Axis) face = Top;
    else if (out.y > Axis) face = Bottom;
    else return true;
    const auto& spans = tile->edges.covered[face];
    if (spans.empty())
        return true;
    const bool alongY = face == Left || face == Right;
    for (int i = 0; i < m->pointCount; ++i) {
        const float t = alongY ? m->points[i].point.y : m->points[i].point.x;
        const bool inside = std::any_of(spans.begin(), spans.end(), [t](const auto& s) {
            return t >= s.first - EdgeTolerance && t <= s.second + EdgeTolerance;
        });
        if (!inside)
            return true;   // part of it touches a real surface (a step up, a wall)
    }
    return false;
}

int entityOf(b2BodyId body) { return int(reinterpret_cast<intptr_t>(b2Body_GetUserData(body))); }

} // namespace

struct PhysicsWorld::Impl
{
    b2WorldId world = b2_nullWorldId;
    b2BodyId ground = b2_nullBodyId;   // fixed anchor for joints attached to "the world"
    std::map<int, Body> bodies;        // entity id -> body
    struct Joint { b2JointId id; JointKind kind; int a = 0, b = 0; QString name; };   // a, b: entity ids (0 = world)
    std::vector<SensorEvent> sensorEvents;
    // Rays cast since the last step (pending), and before it (shown in the overlay).
    std::vector<DebugRay> pendingRays, shownRays;
    static constexpr size_t MaxDebugRays = 2000;
    GameWorld* world_ = nullptr;   // the session's world (same lifetime), for joint checks
    std::map<int, Joint> joints;
    int nextJoint = 1;
    std::vector<Hit> hits;
    QPointF gravity;

    void createBody(const Entity& e, Body& b)
    {
        const Kind kind = kindOf(e);
        b2BodyDef bd = b2DefaultBodyDef();
        bd.type = b2Type(kind);
        bd.position = centreOf(e);
        bd.rotation = b2MakeRot(float(e.rotation * Deg));
        bd.linearVelocity = {float(e.vx), float(e.vy)};
        bd.angularVelocity = float(e.angularVelocity * Deg);
        bd.gravityScale = float(e.gravityScale);
        bd.fixedRotation = e.lockRotation;
        bd.linearDamping = float(std::max(0.0, e.drag));
        bd.angularDamping = float(std::max(0.0, e.drag));
        bd.userData = reinterpret_cast<void*>(intptr_t(e.id));
        b.body = b2CreateBody(world, &bd);

        makeShape(e, b);
        b.last = snapshot(e, 0);
        b.prevX = e.x;
        b.prevY = e.y;
        b.prevRotation = e.rotation;
        placeEdges(e, b);
    }

    // The body's one shape, from the entity's shape, size and material.
    void makeShape(const Entity& e, Body& b)
    {
        b2ShapeDef sd = b2DefaultShapeDef();
        sd.density = densityFor(e);
        sd.material.friction = float(DefaultFriction * std::max(0.0, e.friction));
        sd.material.restitution = float(std::max(0.0, e.bounciness));
        sd.filter = filterFor(e);
        sd.isSensor = e.sensor;           // passes through everything (onTouch still sees it)
        sd.enableSensorEvents = true;     // sensors report what enters them (onSensorEnter); others can be seen
        sd.enableHitEvents = !e.sensor;
        sd.enablePreSolveEvents = true;   // internal edges and one-way platforms (see preSolve)
        sd.userData = &b;
        const ShapeGeometry g = geometryOf(e);
        if (g.kind == ShapeGeometry::Circle) {
            const b2Circle circle{g.centre, g.radius};
            b.shape = b2CreateCircleShape(b.body, &sd, &circle);
        } else {
            b.shape = b2CreatePolygonShape(b.body, &sd, &g.polygon);
        }
    }

    // ---- internal edges (see Edges)
    std::vector<b2AABB> edgeChanges;   // where static boxes appeared, moved or went since the last step

    // After a static box is created, moved, resized or changes kind: its new
    // bounds. Its neighbours' coverage is recomputed before the next step.
    void placeEdges(const Entity& e, Body& b)
    {
        Edges& ed = b.edges;
        if (ed.aligned)
            edgeChanges.push_back(ed.box);
        for (auto& c : ed.covered)
            c.clear();
        ed.aligned = kindOf(e) == Kind::Static && e.shape == EntityShape::Box && !e.oneWay && !e.sensor
                     && std::abs(std::remainder(e.rotation, 90.0)) < 0.01;
        if (ed.aligned) {
            const b2Polygon poly = b2Shape_GetPolygon(b.shape);
            ed.box = b2ComputePolygonAABB(&poly, b2Body_GetTransform(b.body));
            edgeChanges.push_back(ed.box);
        }
    }

    void forgetEdges(Body& b)
    {
        if (b.edges.aligned)
            edgeChanges.push_back(b.edges.box);
        b.edges.aligned = false;
    }

    std::vector<Body*> alignedNear(b2AABB box)
    {
        std::vector<Body*> found;
        b2QueryFilter qf = b2DefaultQueryFilter();
        qf.categoryBits = SolidBit;
        qf.maskBits = SolidBit;
        b2World_OverlapAABB(world, grown(box, 2 * EdgeEpsilon), qf, [](b2ShapeId shape, void* context) {
            auto* b = static_cast<Body*>(b2Shape_GetUserData(shape));
            if (b && b->edges.aligned)
                static_cast<std::vector<Body*>*>(context)->push_back(b);
            return true;
        }, &found);
        return found;
    }

    void computeCovered(Body& t)
    {
        Edges& ed = t.edges;
        for (auto& c : ed.covered)
            c.clear();
        const b2AABB a = ed.box;
        const float eps = EdgeEpsilon;
        const auto add = [&](Face f, float from, float to) {
            if (to - from > eps)
                ed.covered[f].push_back({from, to});
        };
        for (const Body* n : alignedNear(a)) {
            if (n == &t)
                continue;
            const b2AABB s = n->edges.box;
            const float fromY = std::max(a.lowerBound.y, s.lowerBound.y), toY = std::min(a.upperBound.y, s.upperBound.y);
            const float fromX = std::max(a.lowerBound.x, s.lowerBound.x), toX = std::min(a.upperBound.x, s.upperBound.x);
            // A face is covered where the neighbour reaches past it, outwards.
            if (s.lowerBound.x < a.lowerBound.x - eps && s.upperBound.x > a.lowerBound.x - eps)
                add(Left, fromY, toY);
            if (s.upperBound.x > a.upperBound.x + eps && s.lowerBound.x < a.upperBound.x + eps)
                add(Right, fromY, toY);
            if (s.lowerBound.y < a.lowerBound.y - eps && s.upperBound.y > a.lowerBound.y - eps)
                add(Top, fromX, toX);
            if (s.upperBound.y > a.upperBound.y + eps && s.lowerBound.y < a.upperBound.y + eps)
                add(Bottom, fromX, toX);
        }
    }

    void refreshEdges()
    {
        if (edgeChanges.empty())
            return;
        std::vector<Body*> dirty;
        for (const b2AABB& box : edgeChanges)
            for (Body* b : alignedNear(box))
                dirty.push_back(b);
        edgeChanges.clear();
        std::sort(dirty.begin(), dirty.end());
        dirty.erase(std::unique(dirty.begin(), dirty.end()), dirty.end());
        for (Body* b : dirty)
            computeCovered(*b);
    }

    // Applies whatever changed on the entity since the last sync.
    void update(const Entity& e, Body& b)
    {
        Synced& l = b.last;
        const Kind kind = kindOf(e);
        if (kind != l.kind)
            b2Body_SetType(b.body, b2Type(kind));
        if (e.solid != l.solid)
            b2Shape_SetFilter(b.shape, filterFor(e));
        const bool newShape = e.shape != l.shape || e.points != l.points || e.sensor != l.sensor || e.hitboxX != l.hitboxX
                              || e.hitboxY != l.hitboxY || e.hitboxW != l.hitboxW || e.hitboxH != l.hitboxH;
        if (newShape || e.w != l.w || e.h != l.h) {
            // A different outline (or sensor-ness): a new Box2D shape.
            b2DestroyShape(b.shape, false);
            makeShape(e, b);
            b2Body_ApplyMassFromShapes(b.body);
        } else if (e.mass != l.mass || kind != l.kind) {
            b2Shape_SetDensity(b.shape, densityFor(e), true);
        }
        if (e.friction != l.friction)
            b2Shape_SetFriction(b.shape, float(DefaultFriction * std::max(0.0, e.friction)));
        if (e.bounciness != l.bounciness)
            b2Shape_SetRestitution(b.shape, float(std::max(0.0, e.bounciness)));
        if (e.gravityScale != l.gravityScale)
            b2Body_SetGravityScale(b.body, float(e.gravityScale));
        if (e.lockRotation != l.lockRotation)
            b2Body_SetFixedRotation(b.body, e.lockRotation);
        if (e.drag != l.drag) {
            b2Body_SetLinearDamping(b.body, float(std::max(0.0, e.drag)));
            b2Body_SetAngularDamping(b.body, float(std::max(0.0, e.drag)));
        }
        if (e.x != l.x || e.y != l.y || e.rotation != l.rotation || e.w != l.w || e.h != l.h) {
            b2Body_SetTransform(b.body, centreOf(e), b2MakeRot(float(e.rotation * Deg)));
            b.prevX = e.x;   // a script put it here: no drawing in between from where it was
            b.prevY = e.y;
            b.prevRotation = e.rotation;
        }
        if (kind != Kind::Static) {
            if (e.vx != l.vx || e.vy != l.vy)
                b2Body_SetLinearVelocity(b.body, {float(e.vx + l.groundVx), float(e.vy)});
            if (e.angularVelocity != l.angularVelocity)
                b2Body_SetAngularVelocity(b.body, float(e.angularVelocity * Deg));
        }
        if (kind == Kind::Dynamic && (e.x != l.x || e.y != l.y || e.rotation != l.rotation))
            b2Body_SetAwake(b.body, true);
        if ((kind == Kind::Static || l.kind == Kind::Static)
            && (kind != l.kind || e.x != l.x || e.y != l.y || e.rotation != l.rotation || e.w != l.w || e.h != l.h
                || newShape || e.oneWay != l.oneWay))
            placeEdges(e, b);
        l = snapshot(e, l.groundVx);
    }

    // Is this dynamic body standing on something? Also the horizontal speed
    // of an anchored (kinematic) body under it, so it rides along.
    bool standing(b2BodyId body, double* groundVx)
    {
        *groundVx = 0;
        const int capacity = b2Body_GetContactCapacity(body);
        if (capacity == 0)
            return false;
        std::vector<b2ContactData> contacts(static_cast<size_t>(capacity));
        const int n = b2Body_GetContactData(body, contacts.data(), capacity);
        bool onGround = false;
        for (int i = 0; i < n; ++i) {
            const b2Manifold& m = contacts[size_t(i)].manifold;
            bool touching = false;
            for (int p = 0; p < m.pointCount; ++p)
                touching |= m.points[p].separation < 1.0f;   // pixels; ignores "about to touch"
            if (!touching)
                continue;
            const b2BodyId bodyA = b2Shape_GetBody(contacts[size_t(i)].shapeIdA);
            const bool isA = B2_ID_EQUALS(bodyA, body);
            const b2ShapeId mine = isA ? contacts[size_t(i)].shapeIdA : contacts[size_t(i)].shapeIdB;
            const b2ShapeId theirs = isA ? contacts[size_t(i)].shapeIdB : contacts[size_t(i)].shapeIdA;
            if (b2Shape_IsSensor(theirs) || b2Shape_IsSensor(mine))
                continue;
            if (const auto* tb = static_cast<const Body*>(b2Shape_GetUserData(theirs)); tb && tb->last.oneWay
                && !oneWayAllows(theirs, mine))
                continue;
            const float below = isA ? m.normal.y : -m.normal.y;   // normal points A -> B; +y is down
            if (below > 0.5f) {
                onGround = true;
                const b2BodyId other = isA ? b2Shape_GetBody(contacts[size_t(i)].shapeIdB) : bodyA;
                if (b2Body_GetType(other) == b2_kinematicBody)
                    *groundVx = b2Body_GetLinearVelocity(other).x;
            }
        }
        return onGround;
    }

    // Landings. Box2D only makes contact points between shapes less than 1 px
    // apart, and only sweeps a body for tunnelling once it moves more than half
    // its size per step. A player landing at an ordinary jump speed (5-10 px a
    // frame) falls in between: the step it arrives, it ends up a few pixels
    // inside the floor, and Box2D pushes it back out over the next frames.
    //
    // So before each step, every body moving along gravity sweeps its shape
    // along its path. If it would hit a floor (a surface facing against
    // gravity) during this step, it travels only up to that floor, gravity off,
    // for this one step; its real velocity is put back afterwards. Box2D's
    // contact then takes it from there on the next step at the true speed, so
    // bounciness and onCollide speeds are unaffected.
    //
    // Only floors: walls and the side faces of neighbouring floor tiles would
    // stop a body sliding along a tiled floor at every seam.
    struct Held { b2BodyId body; b2Vec2 velocity; float gravityScale; };

    struct LandingCast
    {
        b2BodyId self;
        b2ShapeId shape;
        const Impl* impl;
        b2Vec2 down;            // unit gravity direction
        float length = 0;       // of the body's travel this step
        float dt = 0;
        float distance = -1;    // how far it may travel; -1 = no floor in the way
        bool sideHit = false;   // it meets something that isn't a floor (a corner, a wall)
    };

    // Coming in at a floor's corner, a body can meet its side face first by a
    // hair: the cast reports a wall, yet by the end of the step the body is
    // deep in the floor's top and Box2D pushes it up. Checks the body where the
    // step would leave it: returns how far it would be pushed up out of a floor
    // (0 = it wouldn't).
    struct EndCheck
    {
        b2BodyId self;
        b2ShapeId shape;
        b2Transform end;
        const Impl* impl;
        b2Vec2 down;
        float depth = 0;
    };

    static bool endOverlap(b2ShapeId shape, void* context)
    {
        auto* c = static_cast<EndCheck*>(context);
        const b2BodyId other = b2Shape_GetBody(shape);
        if (B2_ID_EQUALS(other, c->self) || b2Shape_IsSensor(shape) || !isShapeKind(shape)
            || c->impl->jointedWithoutCollision(c->self, other)
            || b2Dot(b2Body_GetLinearVelocity(other), c->down) > 0)   // a floor moving away
            return true;
        if (const auto* ob = static_cast<const Body*>(b2Shape_GetUserData(shape)); ob && ob->last.oneWay
            && !oneWayAllows(shape, c->shape))
            return true;
        const b2Manifold m = collideShapes(c->shape, c->end, shape, b2Body_GetTransform(other));
        if (m.pointCount == 0 || b2Dot(m.normal, c->down) <= 0.7f)   // pushed out sideways: a real wall
            return true;
        for (int i = 0; i < m.pointCount; ++i)
            c->depth = std::max(c->depth, -m.points[i].separation);
        return true;
    }

    static float landingHit(b2ShapeId shape, b2Vec2, b2Vec2 normal, float fraction, void* context)
    {
        auto* c = static_cast<LandingCast*>(context);
        const b2BodyId other = b2Shape_GetBody(shape);
        if (B2_ID_EQUALS(other, c->self) || c->impl->jointedWithoutCollision(c->self, other) || b2Shape_IsSensor(shape)
            || !isShapeKind(shape))
            return -1;
        // A one-way platform only counts if the body is above it.
        if (const auto* ob = static_cast<const Body*>(b2Shape_GetUserData(shape)); ob && ob->last.oneWay
            && !oneWayAllows(shape, c->shape))
            return -1;
        // fraction 0 = already touching it. If it's underneath (the body is
        // standing on it), nothing beyond it matters: the cast would otherwise
        // go straight through a thin pad to the floor below. A wall it is
        // sliding down beside doesn't count.
        if (fraction <= 0) {
            const b2Manifold m = collideShapes(c->shape, b2Body_GetTransform(c->self), shape, b2Body_GetTransform(other));
            if (m.pointCount > 0 && b2Dot(m.normal, c->down) > 0.7f) {   // normal: self -> them
                c->distance = 0;
                return 0;   // stop the cast: no hold
            }
            c->sideHit = true;
            return -1;
        }
        if (b2Dot(normal, c->down) > -0.7f) {
            c->sideHit = true;
            return -1;
        }
        // A floor that moves (a lift, another body) is swept where it is now.
        // One moving away (a lift going down): leave it to Box2D, or a rider
        // would be held where the lift was and never touch it. One coming up
        // meets the body sooner.
        const float floorTravel = b2Dot(b2Body_GetLinearVelocity(other), c->down) * c->dt;
        if (floorTravel > 0)
            return -1;
        const float distance = std::max(0.0f, fraction * c->length + floorTravel);
        if (c->distance < 0 || distance < c->distance)
            c->distance = distance;
        return fraction;
    }

    bool jointedWithoutCollision(b2BodyId a, b2BodyId b) const
    {
        const int ea = entityOf(a), eb = entityOf(b);
        for (const auto& [handle, j] : joints)
            if (((j.a == ea && j.b == eb) || (j.a == eb && j.b == ea)) && b2Joint_IsValid(j.id)
                && !b2Joint_GetCollideConnected(j.id))
                return true;
        return false;
    }

    std::vector<Held> holdLandings(float dt)
    {
        std::vector<Held> held;
        const b2Vec2 g = vec(gravity);
        const float gLength = b2Length(g);
        if (gLength <= 0 || dt <= 0)
            return held;
        const b2Vec2 down = b2MulSV(1 / gLength, g);
        // How far gravity carries a body in one step of 4 substeps.
        const float gravityTravel = dt * dt * (4 + 1) / (2.0f * 4);

        for (const auto& [id, b] : bodies) {
            if (b.last.kind != Kind::Dynamic || b.last.sensor || !b2Body_IsAwake(b.body))
                continue;
            const b2Vec2 v = b2Body_GetLinearVelocity(b.body);
            const float gs = b2Body_GetGravityScale(b.body);
            const b2Vec2 travel = b2MulAdd(b2MulSV(dt, v), gs * gravityTravel, g);
            // Box2D's own contacts catch anything within 1 px; only falls matter.
            if (b2Length(travel) < 1 || b2Dot(travel, down) <= 0)
                continue;

            const b2Transform xf = b2Body_GetTransform(b.body);
            const b2ShapeProxy proxy = proxyOf(b.shape, xf);
            const b2Filter f = b2Shape_GetFilter(b.shape);
            b2QueryFilter qf = b2DefaultQueryFilter();
            qf.categoryBits = f.categoryBits;
            qf.maskBits = f.maskBits;

            LandingCast cast{b.body, b.shape, this, down, b2Length(travel), dt};
            b2World_CastShape(world, &proxy, travel, qf, &landingHit, &cast);
            if (cast.distance < 0 && cast.sideHit) {
                // Grazed a corner: if it would end up in a floor's top, land it
                // on top, keeping its sideways travel.
                EndCheck end{b.body, b.shape, {b2Add(xf.p, travel), xf.q}, this, down};
                const b2AABB now = b2Shape_GetAABB(b.shape);
                const b2AABB box{b2Add(now.lowerBound, travel), b2Add(now.upperBound, travel)};
                b2World_OverlapAABB(world, box, qf, &endOverlap, &end);
                const float fall = b2Dot(travel, down);
                if (end.depth >= 0.5f && end.depth < fall) {
                    held.push_back({b.body, v, gs});
                    b2Body_SetGravityScale(b.body, 0);
                    b2Body_SetLinearVelocity(b.body, b2MulSV(1 / dt, b2MulSub(travel, end.depth, down)));
                }
                continue;
            }
            if (cast.distance < 0.5f)   // no floor in the way, or close enough for Box2D
                continue;

            held.push_back({b.body, v, gs});
            b2Body_SetGravityScale(b.body, 0);
            b2Body_SetLinearVelocity(b.body, b2MulSV(cast.distance / (cast.length * dt), travel));
        }
        return held;
    }

    void releaseLandings(const std::vector<Held>& held, float dt)
    {
        const b2Vec2 g = vec(gravity);
        for (const Held& h : held) {
            if (!b2Body_IsValid(h.body))
                continue;
            b2Body_SetGravityScale(h.body, h.gravityScale);
            // The speed it reached by the floor, as if nothing had slowed it.
            b2Body_SetLinearVelocity(h.body, b2MulAdd(h.velocity, h.gravityScale * dt, g));
        }
    }

    b2BodyId bodyFor(GameWorld& world, int id, bool dynamicOnly, QString* error)
    {
        Entity* e = world.find(id);
        if (!e) {
            if (error) *error = "the entity has been destroyed";
            return b2_nullBodyId;
        }
        const Kind kind = kindOf(*e);
        if (kind == Kind::None || (dynamicOnly && kind != Kind::Dynamic)) {
            if (error)
                *error = dynamicOnly ? QStringLiteral("%1 needs physics = true (and not anchored)").arg(e->name)
                                     : QStringLiteral("%1 needs physics, solid or anchored = true").arg(e->name);
            return b2_nullBodyId;
        }
        auto it = bodies.find(id);
        if (it == bodies.end()) {
            Body& b = bodies[id];
            createBody(*e, b);
            return b.body;
        }
        update(*e, it->second);   // so it acts on what the script just set
        return it->second.body;
    }
};

PhysicsWorld::PhysicsWorld()
    : d(std::make_unique<Impl>())
{
    static const bool unitsSet = [] { b2SetLengthUnitsPerMeter(PixelsPerMeter); return true; }();
    Q_UNUSED(unitsSet);

    b2WorldDef def = b2DefaultWorldDef();
    def.gravity = {0, 0};
    def.hitEventThreshold = 40;   // pixels/second: slower bumps aren't reported to onCollide
    d->world = b2CreateWorld(&def);
    b2World_SetPreSolveCallback(d->world, &preSolve, nullptr);

    b2BodyDef ground = b2DefaultBodyDef();
    d->ground = b2CreateBody(d->world, &ground);
}

PhysicsWorld::~PhysicsWorld()
{
    if (b2World_IsValid(d->world))
        b2DestroyWorld(d->world);
}

void PhysicsWorld::step(GameWorld& world, double dt)
{
    // The rays cast this frame (in onUpdate) are the ones the overlay shows.
    d->shownRays.swap(d->pendingRays);
    d->pendingRays.clear();
    sync(world);
    applyPending(world);

    // 4. Simulate.
    if (dt > 0) {
        d->refreshEdges();
        const std::vector<Impl::Held> held = d->holdLandings(float(dt));
        b2World_Step(d->world, float(dt), 4);
        d->releaseLandings(held, float(dt));
    }
    writeBack(world);
}

void PhysicsWorld::sync(GameWorld& world)
{
    // 1. Gravity (wakes sleeping bodies, or they'd hang in the air).
    if (world.gravity != d->gravity) {
        d->gravity = world.gravity;
        b2World_SetGravity(d->world, vec(world.gravity));
        for (auto& [id, b] : d->bodies)
            if (b.last.kind == Kind::Dynamic)
                b2Body_SetAwake(b.body, true);
    }

    // 2. Bodies for destroyed entities, or ones that no longer need a body.
    for (auto it = d->bodies.begin(); it != d->bodies.end();) {
        const Entity* e = world.find(it->first);
        if (!e || kindOf(*e) == Kind::None) {
            if (Entity* gone = world.find(it->first)) {   // lost its body: drawn where it is
                gone->drawOffset = {};
                gone->drawRotationOffset = 0;
            }
            d->forgetEdges(it->second);
            b2DestroyBody(it->second.body);   // also destroys its joints
            it = d->bodies.erase(it);
        } else {
            ++it;
        }
    }

    // 3. New bodies, and changes made by scripts.
    for (const auto& [id, e] : world.entities()) {
        if (kindOf(e) == Kind::None)
            continue;
        auto it = d->bodies.find(id);
        if (it == d->bodies.end())
            d->createBody(e, d->bodies[id]);
        else
            d->update(e, it->second);
    }
}

// Forces from this frame (and frames without a step before it), spread over the
// steps this frame makes: each step gets its share for as long as it lasts.
void PhysicsWorld::applyPending(GameWorld& world)
{
    if (m_pending.empty() || m_stepSpan <= 0)
        return;
    for (const PendingForce& f : m_pending) {
        const b2BodyId body = d->bodyFor(world, f.id, true, nullptr);
        if (B2_IS_NULL(body))
            continue;   // destroyed or no longer a physics body
        const QPointF force = f.value / m_stepSpan;
        if (f.torque)
            b2Body_ApplyTorque(body, float(force.x()), true);
        else
            b2Body_ApplyForce(body, vec(force), f.at ? vec(*f.at) : b2Body_GetWorldCenterOfMass(body), true);
    }
}

void PhysicsWorld::interpolate(GameWorld& world, double alpha)
{
    const double back = 1 - std::clamp(alpha, 0.0, 1.0);
    for (auto& [id, b] : d->bodies) {
        Entity* e = world.find(id);
        if (!e)
            continue;
        if (b.last.kind == Kind::Static || e->x != b.last.x || e->y != b.last.y || e->rotation != b.last.rotation) {
            e->drawOffset = {};   // not moved by physics, or a script put it somewhere: draw it there
            e->drawRotationOffset = 0;
            continue;
        }
        e->drawOffset = QPointF(b.prevX - e->x, b.prevY - e->y) * back;
        e->drawRotationOffset = (b.prevRotation - e->rotation) * back;
    }
}

void PhysicsWorld::writeBack(GameWorld& world)
{
    // 5. Write the results back.
    for (auto& [id, b] : d->bodies) {
        if (b.last.kind == Kind::Static)
            continue;
        Entity* e = world.find(id);
        b.prevX = b.last.x;
        b.prevY = b.last.y;
        b.prevRotation = b.last.rotation;
        const b2Vec2 p = b2Body_GetPosition(b.body);
        const b2Vec2 v = b2Body_GetLinearVelocity(b.body);
        const double angle = b2Rot_GetAngle(b2Body_GetRotation(b.body)) / Deg;
        e->x = p.x - e->w / 2;
        e->y = p.y - e->h / 2;
        // Keep rotation continuous (400 stays 400ish, not 40) for scripts.
        e->rotation = b.last.rotation + std::remainder(angle - b.last.rotation, 360.0);
        e->angularVelocity = b2Body_GetAngularVelocity(b.body) / Deg;
        double groundVx = 0;
        if (b.last.kind == Kind::Dynamic)
            e->onGround = d->standing(b.body, &groundVx);
        e->vx = v.x - groundVx;
        e->vy = v.y;
        b.last = snapshot(*e, groundVx);
    }

    // 6. Collisions for entity:onCollide.
    const b2ContactEvents events = b2World_GetContactEvents(d->world);
    for (int i = 0; i < events.hitCount; ++i) {
        const b2ContactHitEvent& h = events.hitEvents[i];
        if (!b2Shape_IsValid(h.shapeIdA) || !b2Shape_IsValid(h.shapeIdB))
            continue;
        Hit hit;
        hit.a = entityOf(b2Shape_GetBody(h.shapeIdA));
        hit.b = entityOf(b2Shape_GetBody(h.shapeIdB));
        hit.point = QPointF(h.point.x, h.point.y);
        hit.normal = QPointF(h.normal.x, h.normal.y);
        hit.speed = h.approachSpeed;
        if (hit.a && hit.b)
            d->hits.push_back(hit);
    }

    // 7. Sensor events for entity:onSensorEnter / onSensorExit. Box2D finds
    // these with its broadphase, so they cost nothing per frame when nothing moves.
    const b2SensorEvents sensors = b2World_GetSensorEvents(d->world);
    auto addSensorEvent = [&](b2ShapeId sensor, b2ShapeId visitor, bool begin) {
        if (!b2Shape_IsValid(sensor) || !b2Shape_IsValid(visitor))
            return;   // destroyed (its entity is gone; nothing to report)
        const int s = entityOf(b2Shape_GetBody(sensor)), v = entityOf(b2Shape_GetBody(visitor));
        if (s && v && s != v)
            d->sensorEvents.push_back({s, v, begin});
    };
    for (int i = 0; i < sensors.beginCount; ++i)
        addSensorEvent(sensors.beginEvents[i].sensorShapeId, sensors.beginEvents[i].visitorShapeId, true);
    for (int i = 0; i < sensors.endCount; ++i)
        addSensorEvent(sensors.endEvents[i].sensorShapeId, sensors.endEvents[i].visitorShapeId, false);
}

std::vector<PhysicsWorld::SensorEvent> PhysicsWorld::takeSensorEvents()
{
    return std::exchange(d->sensorEvents, {});
}

// ---------------------------------------------------------------- character mover

namespace {

constexpr float MoverSkin = 0.5f;   // pixels: surfaces this close count as touching (resting on the floor)

bool moverIgnores(b2ShapeId shape, int self)
{
    return b2Shape_IsSensor(shape) || entityOf(b2Shape_GetBody(shape)) == self;
}

bool isOneWay(b2ShapeId shape)
{
    const auto* b = static_cast<const Body*>(b2Shape_GetUserData(shape));
    return b && b->last.oneWay;
}

struct MoverContext
{
    int self = 0;
    b2Vec2 delta{};                       // the whole move asked for
    std::vector<b2CollisionPlane> planes;
    std::vector<int> planeEntities;
};

// Collected by b2World_CollideMover: the surfaces the capsule (grown by the
// skin) touches or overlaps. Offsets are put back to the real capsule, so a
// surface within the skin is a plane with a small gap: it stops movement into
// it, without pushing.
bool collectPlane(b2ShapeId shape, const b2PlaneResult* result, void* context)
{
    auto* c = static_cast<MoverContext*>(context);
    if (!result->hit || moverIgnores(shape, c->self))
        return true;
    b2Plane plane = result->plane;
    plane.offset -= MoverSkin;
    // One-way platforms: only their top, and only when not moving up through it.
    if (isOneWay(shape)) {
        const b2Vec2 up = upOf(shape);
        if (b2Dot(plane.normal, up) < 0.5f || b2Dot(c->delta, up) > 0 || plane.offset > 4)
            return true;
    }
    if (c->planes.size() < 32) {
        c->planes.push_back({plane, FLT_MAX, 0, true});
        c->planeEntities.push_back(entityOf(b2Shape_GetBody(shape)));
    }
    return true;
}

struct MoverCast
{
    int self = 0;
    b2Vec2 translation{};
    float fraction = 1;
    b2Vec2 normal{};
    int other = 0;
};

} // namespace

PhysicsWorld::MoveResult PhysicsWorld::move(GameWorld& world, int id, QPointF delta)
{
    MoveResult r;
    Entity* e = world.find(id);
    if (!e || e->folder)
        return r;
    sync(world);   // bodies for entities spawned or moved this frame

    // The capsule, in the entity's frame: along the hitbox's longer side.
    const QPointF off = physics::hitboxOffset(*e);
    const double hw = std::max(0.0, e->hitboxW) * e->w, hh = std::max(0.0, e->hitboxH) * e->h;
    double radius = std::min(hw, hh) / 2;
    QPointF c1 = off, c2 = off;
    if (e->shape != EntityShape::Circle && hw > hh) {
        c1 -= QPointF(hw / 2 - radius, 0);
        c2 += QPointF(hw / 2 - radius, 0);
    } else if (e->shape != EntityShape::Circle && hh > hw) {
        c1 -= QPointF(0, hh / 2 - radius);
        c2 += QPointF(0, hh / 2 - radius);
    }
    radius = std::max(0.5, radius);
    if (e->rotation != 0) {
        QTransform t;
        t.rotate(e->rotation);
        c1 = t.map(c1);
        c2 = t.map(c2);
    }
    const b2Vec2 start = centreOf(*e);
    const b2Vec2 target = b2Add(start, vec(delta));
    b2Vec2 pos = start;

    b2QueryFilter filter = b2DefaultQueryFilter();
    filter.categoryBits = SolidBit;
    filter.maskBits = SolidBit;
    MoverContext ctx;
    ctx.self = id;
    ctx.delta = vec(delta);
    auto note = [&r](b2Vec2 normal, int other) {
        r.hit = true;
        r.normal = QPointF(normal.x, normal.y);
        r.other = other;
        if (normal.y < -0.7f)       // y grows downwards: facing up = a floor
            r.floor = true;
        else if (normal.y > 0.7f)
            r.ceiling = true;
        else
            r.wall = true;
    };

    for (int iteration = 0; iteration < 5; ++iteration) {
        const b2Vec2 p1 = b2Add(pos, vec(c1)), p2 = b2Add(pos, vec(c2));
        ctx.planes.clear();
        ctx.planeEntities.clear();
        const b2Capsule grown{p1, p2, float(radius) + MoverSkin};
        b2World_CollideMover(d->world, &grown, filter, &collectPlane, &ctx);
        const b2PlaneSolverResult solved = b2SolvePlanes(b2Sub(target, pos), ctx.planes.data(), int(ctx.planes.size()));
        for (size_t i = 0; i < ctx.planes.size(); ++i)   // what it pushed against, or rests on and moves into
            if (ctx.planes[i].push > 0 || b2Dot(ctx.planes[i].plane.normal, ctx.delta) < -0.001f)
                note(ctx.planes[i].plane.normal, ctx.planeEntities[i]);

        // Sweep along the solved move: stop at the first thing in the way
        // (shapes it already overlaps are left to the planes).
        MoverCast cast;
        cast.self = id;
        cast.translation = solved.translation;
        if (b2LengthSquared(solved.translation) > 0) {
            const b2Vec2 pts[2] = {p1, p2};
            const b2ShapeProxy proxy = b2MakeProxy(pts, 2, float(radius));
            b2World_CastShape(d->world, &proxy, solved.translation, filter,
                              [](b2ShapeId shape, b2Vec2, b2Vec2 normal, float fraction, void* context) -> float {
                auto* c = static_cast<MoverCast*>(context);
                if (fraction <= 0 || moverIgnores(shape, c->self))
                    return -1;
                if (isOneWay(shape) && (b2Dot(normal, upOf(shape)) < 0.5f || b2Dot(c->translation, upOf(shape)) >= 0))
                    return -1;
                if (fraction < c->fraction) {
                    c->fraction = fraction;
                    c->normal = normal;
                    c->other = entityOf(b2Shape_GetBody(shape));
                }
                return fraction;
            }, &cast);
        }
        const b2Vec2 step = b2MulSV(cast.fraction, solved.translation);
        pos = b2Add(pos, step);
        if (cast.fraction < 1)
            note(cast.normal, cast.other);
        if (b2LengthSquared(step) < 0.01f * 0.01f || b2LengthSquared(b2Sub(target, pos)) < 0.01f * 0.01f)
            break;
    }

    r.moved = QPointF(pos.x - start.x, pos.y - start.y);
    e->x += r.moved.x();
    e->y += r.moved.y();
    e->onGround = r.floor;
    return r;
}

// ---------------------------------------------------------------- raycasts

std::vector<PhysicsWorld::RayHit> PhysicsWorld::raycast(GameWorld& world, QPointF from, QPointF to, const RayOptions& options)
{
    sync(world);   // bodies for entities spawned or changed this frame
    struct Context
    {
        const RayOptions* options;
        b2Vec2 direction;
        std::vector<RayHit> hits;
        GameWorld* world;
    } ctx{&options, b2Normalize(vec(to - from)), {}, &world};
    const b2Vec2 translation = vec(to - from);
    const float length = b2Length(translation);
    if (length <= 0)
        return {};

    b2World_CastRay(d->world, vec(from), translation, b2DefaultQueryFilter(),
                    [](b2ShapeId shape, b2Vec2 point, b2Vec2 normal, float fraction, void* context) -> float {
        auto* c = static_cast<Context*>(context);
        const int id = entityOf(b2Shape_GetBody(shape));
        if (!id || c->options->ignore.count(id) || (b2Shape_IsSensor(shape) && !c->options->sensors))
            return -1;   // skip it, keep going
        if (const Entity* e = c->world->find(id); e && !e->canQuery)
            return -1;
        // One-way platforms only stop rays coming at their top side.
        if (const auto* b = static_cast<const Body*>(b2Shape_GetUserData(shape)); b && b->last.oneWay
            && b2Dot(normal, upOf(shape)) < 0.5f)
            return -1;
        c->hits.push_back({id, QPointF(point.x, point.y), QPointF(normal.x, normal.y), fraction, 0});
        return c->options->all ? 1.0f : fraction;   // all: keep going; else: only closer hits from now on
    }, &ctx);

    for (RayHit& h : ctx.hits)
        h.distance = h.fraction * length;
    std::sort(ctx.hits.begin(), ctx.hits.end(), [](const RayHit& a, const RayHit& b) { return a.fraction < b.fraction; });
    if (!options.all && ctx.hits.size() > 1)
        ctx.hits.resize(1);
    if (d->pendingRays.size() < Impl::MaxDebugRays) {
        DebugRay ray{from, to, !ctx.hits.empty(), {}, {}};
        if (ray.hit) {
            ray.point = ctx.hits.front().point;
            ray.normal = ctx.hits.front().normal;
        }
        d->pendingRays.push_back(ray);
    }
    return ctx.hits;
}

const std::vector<PhysicsWorld::DebugRay>& PhysicsWorld::debugRays() const
{
    return d->shownRays;
}

std::vector<PhysicsWorld::DebugContact> PhysicsWorld::debugContacts() const
{
    std::vector<DebugContact> out;
    std::vector<b2ContactData> data;
    for (const auto& [id, b] : d->bodies) {
        if (!b2Body_IsValid(b.body) || b2Body_GetType(b.body) == b2_staticBody)
            continue;   // static ones never touch each other: the moving side lists every contact
        const int capacity = b2Body_GetContactCapacity(b.body);
        if (capacity <= 0)
            continue;
        data.resize(size_t(capacity));
        const int n = b2Body_GetContactData(b.body, data.data(), capacity);
        for (int i = 0; i < n; ++i) {
            const b2ContactData& c = data[size_t(i)];
            if (!b2Shape_IsValid(c.shapeIdA) || !b2Shape_IsValid(c.shapeIdB))
                continue;
            // Two moving bodies both list it: keep the copy where the other one isn't moving or this is A.
            const b2BodyId other = B2_ID_EQUALS(b2Shape_GetBody(c.shapeIdA), b.body) ? b2Shape_GetBody(c.shapeIdB)
                                                                                     : b2Shape_GetBody(c.shapeIdA);
            if (b2Body_GetType(other) != b2_staticBody && !B2_ID_EQUALS(b2Shape_GetBody(c.shapeIdA), b.body))
                continue;
            for (int k = 0; k < c.manifold.pointCount; ++k) {
                const b2ManifoldPoint& mp = c.manifold.points[k];
                out.push_back({QPointF(mp.point.x, mp.point.y), QPointF(c.manifold.normal.x, c.manifold.normal.y),
                               mp.normalImpulse});
            }
        }
    }
    return out;
}

std::vector<PhysicsWorld::Hit> PhysicsWorld::takeHits()
{
    return std::exchange(d->hits, {});
}

// ---------------------------------------------------------------- forces

bool PhysicsWorld::applyForce(GameWorld& world, int id, QPointF force, std::optional<QPointF> at, QString* error)
{
    const b2BodyId body = d->bodyFor(world, id, true, error);
    if (B2_IS_NULL(body))
        return false;
    m_pending.push_back({id, force * m_frameTime, at, false});   // applied by the coming steps (applyPending)
    return true;
}

bool PhysicsWorld::applyImpulse(GameWorld& world, int id, QPointF impulse, std::optional<QPointF> at, QString* error)
{
    const b2BodyId body = d->bodyFor(world, id, true, error);
    if (B2_IS_NULL(body))
        return false;
    b2Body_ApplyLinearImpulse(body, vec(impulse), at ? vec(*at) : b2Body_GetWorldCenterOfMass(body), true);
    // The velocity changed now; let the entity show it right away.
    Entity* e = world.find(id);
    Body& b = d->bodies[id];
    const b2Vec2 v = b2Body_GetLinearVelocity(body);
    e->vx = v.x - b.last.groundVx;
    e->vy = v.y;
    e->angularVelocity = b2Body_GetAngularVelocity(body) / Deg;
    b.last.vx = e->vx;
    b.last.vy = e->vy;
    b.last.angularVelocity = e->angularVelocity;
    return true;
}

bool PhysicsWorld::applyTorque(GameWorld& world, int id, double torque, QString* error)
{
    const b2BodyId body = d->bodyFor(world, id, true, error);
    if (B2_IS_NULL(body))
        return false;
    m_pending.push_back({id, QPointF(torque * m_frameTime, 0), std::nullopt, true});
    return true;
}

// ---------------------------------------------------------------- joints

int PhysicsWorld::createJoint(GameWorld& world, JointKind kind, int a, int b, const JointOptions& o, QString* error)
{
    if (a == b) {
        if (error) *error = "can't join an entity to itself";
        return 0;
    }
    const b2BodyId bodyA = d->bodyFor(world, a, false, error);
    if (B2_IS_NULL(bodyA))
        return 0;
    const b2BodyId bodyB = b ? d->bodyFor(world, b, false, error) : d->ground;
    if (B2_IS_NULL(bodyB))
        return 0;

    const b2Vec2 worldA = vec(o.anchorA), worldB = vec(o.anchorB);
    const float angleA = b2Rot_GetAngle(b2Body_GetRotation(bodyA));
    const float angleB = b2Rot_GetAngle(b2Body_GetRotation(bodyB));
    b2JointId joint = b2_nullJointId;

    switch (kind) {
    case JointKind::Hinge: {
        // Box2D measures B relative to A, so the entity being hinged is B:
        // then a positive angle / motor speed turns it clockwise, like rotation.
        b2RevoluteJointDef def = b2DefaultRevoluteJointDef();
        def.bodyIdA = bodyB;
        def.bodyIdB = bodyA;
        def.localAnchorA = b2Body_GetLocalPoint(bodyB, worldA);
        def.localAnchorB = b2Body_GetLocalPoint(bodyA, worldA);
        def.referenceAngle = angleA - angleB;
        if (o.minAngle || o.maxAngle) {
            def.enableLimit = true;
            def.lowerAngle = float(o.minAngle.value_or(-180) * Deg);
            def.upperAngle = float(o.maxAngle.value_or(180) * Deg);
        }
        if (o.motorSpeed) {
            def.enableMotor = true;
            def.motorSpeed = float(*o.motorSpeed * Deg);
            def.maxMotorTorque = float(o.maxTorque.value_or(1e9));
        }
        def.collideConnected = o.collide;
        joint = b2CreateRevoluteJoint(d->world, &def);
        break;
    }
    case JointKind::Rope:
    case JointKind::Spring: {
        b2DistanceJointDef def = b2DefaultDistanceJointDef();
        def.bodyIdA = bodyA;
        def.bodyIdB = bodyB;
        def.localAnchorA = b2Body_GetLocalPoint(bodyA, worldA);
        def.localAnchorB = b2Body_GetLocalPoint(bodyB, worldB);
        const float length = float(o.length.value_or(b2Distance(worldA, worldB)));
        def.length = std::max(length, 1.0f);
        def.enableSpring = true;
        if (kind == JointKind::Rope) {
            // A spring with no stiffness is slack; the limit stops it at full length.
            def.hertz = 0;
            def.enableLimit = true;
            def.minLength = 0;
            def.maxLength = def.length;
        } else {
            def.hertz = float(o.stiffness);
            def.dampingRatio = float(o.damping);
        }
        def.collideConnected = o.collide;
        joint = b2CreateDistanceJoint(d->world, &def);
        break;
    }
    case JointKind::Weld: {
        b2WeldJointDef def = b2DefaultWeldJointDef();
        def.bodyIdA = bodyA;
        def.bodyIdB = bodyB;
        def.localAnchorA = b2Body_GetLocalPoint(bodyA, worldA);
        def.localAnchorB = b2Body_GetLocalPoint(bodyB, worldA);
        def.referenceAngle = angleB - angleA;
        def.collideConnected = o.collide;
        joint = b2CreateWeldJoint(d->world, &def);
        break;
    }
    }

    const int handle = d->nextJoint++;
    d->joints[handle] = {joint, kind, a, b, o.name};
    d->world_ = &world;
    return handle;
}

bool PhysicsWorld::jointAlive(int joint) const
{
    auto it = d->joints.find(joint);
    if (it == d->joints.end() || !b2Joint_IsValid(it->second.id))
        return false;
    // An entity destroyed this frame: its body only goes at the next step,
    // but the joint is already gone as far as scripts are concerned.
    const Impl::Joint& j = it->second;
    if (d->world_) {
        const auto gone = [this](int id) {
            const Entity* e = d->world_->find(id);
            return id != 0 && (!e || !(e->physics || e->solid || e->anchored));
        };
        if (gone(j.a) || gone(j.b)) {
            b2DestroyJoint(j.id);
            d->joints.erase(it);
            return false;
        }
    }
    return true;
}

void PhysicsWorld::destroyJoint(int joint)
{
    auto it = d->joints.find(joint);
    if (it == d->joints.end())
        return;
    if (b2Joint_IsValid(it->second.id))
        b2DestroyJoint(it->second.id);
    d->joints.erase(it);
}

std::vector<PhysicsWorld::JointInfo> PhysicsWorld::listJoints() const
{
    std::vector<JointInfo> out;
    for (const auto& [handle, j] : d->joints) {
        if (!b2Joint_IsValid(j.id))
            continue;
        if (d->world_) {   // like jointAlive, without tidying up (this is const)
            const auto gone = [this](int id) {
                const Entity* e = d->world_->find(id);
                return id != 0 && (!e || kindOf(*e) == Kind::None);
            };
            if (gone(j.a) || gone(j.b))
                continue;
        }
        out.push_back({handle, j.kind, j.a, j.b, j.name});
    }
    return out;
}

bool PhysicsWorld::parseJointKind(const QString& name, JointKind* out)
{
    for (JointKind k : {JointKind::Hinge, JointKind::Rope, JointKind::Spring, JointKind::Weld})
        if (name.compare(QLatin1String(jointKindName(k)), Qt::CaseInsensitive) == 0) {
            *out = k;
            return true;
        }
    return false;
}

QString PhysicsWorld::jointName(int joint) const
{
    auto it = d->joints.find(joint);
    return it == d->joints.end() ? QString() : it->second.name;
}

void PhysicsWorld::setJointName(int joint, const QString& name)
{
    auto it = d->joints.find(joint);
    if (it != d->joints.end())
        it->second.name = name;
}

int PhysicsWorld::findJoint(const QString& name) const
{
    for (const JointInfo& j : listJoints())
        if (j.name == name)
            return j.handle;
    return 0;
}

const char* PhysicsWorld::jointKindName(JointKind kind)
{
    switch (kind) {
    case JointKind::Hinge:  return "hinge";
    case JointKind::Rope:   return "rope";
    case JointKind::Spring: return "spring";
    case JointKind::Weld:   return "weld";
    }
    return "joint";
}

std::vector<PhysicsWorld::DebugJoint> PhysicsWorld::debugJoints() const
{
    std::vector<DebugJoint> out;
    for (const auto& [handle, j] : d->joints) {
        if (!b2Joint_IsValid(j.id))
            continue;
        const b2Vec2 a = b2Body_GetWorldPoint(b2Joint_GetBodyA(j.id), b2Joint_GetLocalAnchorA(j.id));
        const b2Vec2 b = b2Body_GetWorldPoint(b2Joint_GetBodyB(j.id), b2Joint_GetLocalAnchorB(j.id));
        out.push_back({j.kind, QPointF(a.x, a.y), QPointF(b.x, b.y)});
    }
    return out;
}

int PhysicsWorld::bodyState(int entityId) const
{
    auto it = d->bodies.find(entityId);
    if (it == d->bodies.end() || !b2Body_IsValid(it->second.body))
        return -1;
    return b2Body_IsAwake(it->second.body) ? 1 : 0;
}

PhysicsWorld::JointKind PhysicsWorld::jointKind(int joint) const
{
    auto it = d->joints.find(joint);
    return it == d->joints.end() ? JointKind::Weld : it->second.kind;
}

double PhysicsWorld::jointAngle(int joint) const
{
    return jointAlive(joint) && jointKind(joint) == JointKind::Hinge
               ? b2RevoluteJoint_GetAngle(d->joints.at(joint).id) / Deg : 0;
}

double PhysicsWorld::jointMotorSpeed(int joint) const
{
    return jointAlive(joint) && jointKind(joint) == JointKind::Hinge
               ? b2RevoluteJoint_GetMotorSpeed(d->joints.at(joint).id) / Deg : 0;
}

void PhysicsWorld::setJointMotorSpeed(int joint, double degreesPerSecond)
{
    if (!jointAlive(joint) || jointKind(joint) != JointKind::Hinge)
        return;
    const b2JointId id = d->joints.at(joint).id;
    if (!b2RevoluteJoint_IsMotorEnabled(id)) {
        b2RevoluteJoint_EnableMotor(id, true);
        b2RevoluteJoint_SetMaxMotorTorque(id, 1e9f);
    }
    b2RevoluteJoint_SetMotorSpeed(id, float(degreesPerSecond * Deg));
    b2Joint_WakeBodies(id);
}

double PhysicsWorld::jointLength(int joint) const
{
    if (!jointAlive(joint))
        return 0;
    const JointKind k = jointKind(joint);
    return k == JointKind::Rope || k == JointKind::Spring ? b2DistanceJoint_GetLength(d->joints.at(joint).id) : 0;
}

void PhysicsWorld::setJointLength(int joint, double length)
{
    if (!jointAlive(joint))
        return;
    const JointKind k = jointKind(joint);
    if (k != JointKind::Rope && k != JointKind::Spring)
        return;
    const b2JointId id = d->joints.at(joint).id;
    b2DistanceJoint_SetLength(id, float(std::max(length, 1.0)));
    if (k == JointKind::Rope)
        b2DistanceJoint_SetLengthRange(id, 0, float(std::max(length, 1.0)));
    b2Joint_WakeBodies(id);
}

} // namespace lumen
