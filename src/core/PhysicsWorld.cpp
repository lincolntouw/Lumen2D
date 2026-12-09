#include "core/PhysicsWorld.h"

#include <box2d/box2d.h>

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
    if (e.solid)
        return Kind::Static;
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

float densityFor(const Entity& e) { return float(std::max(e.mass, 1e-6) / (e.w * e.h)); }
b2Vec2 centreOf(const Entity& e) { return {float(e.x + e.w / 2), float(e.y + e.h / 2)}; }
b2Vec2 vec(QPointF p) { return {float(p.x()), float(p.y())}; }

// The entity fields as they were last given to / read from Box2D. A field
// that differs from this was changed by a script (or the editor) since.
struct Synced
{
    Kind kind = Kind::None;
    double x = 0, y = 0, w = 0, h = 0, rotation = 0;
    double vx = 0, vy = 0, angularVelocity = 0;
    bool solid = false, lockRotation = false;
    double mass = 1, friction = 1, bounciness = 0, gravityScale = 1;
    double groundVx = 0;   // velocity of the anchored body it stands on (vx is relative to it)
};

Synced snapshot(const Entity& e, double groundVx)
{
    Synced s;
    s.kind = kindOf(e);
    s.x = e.x; s.y = e.y; s.w = e.w; s.h = e.h; s.rotation = e.rotation;
    s.vx = e.vx; s.vy = e.vy; s.angularVelocity = e.angularVelocity;
    s.solid = e.solid; s.lockRotation = e.lockRotation;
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
};

constexpr float EdgeEpsilon = 0.1f;    // pixels: boxes this close count as touching
constexpr float EdgeTolerance = 1.0f;  // pixels: contact points this close to a covered stretch are on it

b2AABB grown(b2AABB box, float by) { return {{box.lowerBound.x - by, box.lowerBound.y - by}, {box.upperBound.x + by, box.upperBound.y + by}}; }

// Called by Box2D for every contact before it's solved (single-threaded here:
// the world has no task system). Returns false to drop the contact.
bool preSolve(b2ShapeId shapeA, b2ShapeId shapeB, b2Manifold* m, void*)
{
    if (m->pointCount == 0)
        return true;
    const auto* a = static_cast<const Body*>(b2Shape_GetUserData(shapeA));
    const auto* b = static_cast<const Body*>(b2Shape_GetUserData(shapeB));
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
    struct Joint { b2JointId id; JointKind kind; int a = 0, b = 0; };   // a, b: entity ids (0 = world)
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
        bd.userData = reinterpret_cast<void*>(intptr_t(e.id));
        b.body = b2CreateBody(world, &bd);

        b2ShapeDef sd = b2DefaultShapeDef();
        sd.density = densityFor(e);
        sd.material.friction = float(DefaultFriction * std::max(0.0, e.friction));
        sd.material.restitution = float(std::max(0.0, e.bounciness));
        sd.filter = filterFor(e.solid);
        sd.enableHitEvents = true;
        sd.enablePreSolveEvents = true;   // internal edges (see preSolve)
        sd.userData = &b;
        const b2Polygon box = b2MakeBox(float(e.w / 2), float(e.h / 2));
        b.shape = b2CreatePolygonShape(b.body, &sd, &box);
        b.last = snapshot(e, 0);
        placeEdges(e, b);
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
        ed.aligned = kindOf(e) == Kind::Static && std::abs(std::remainder(e.rotation, 90.0)) < 0.01;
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
            b2Shape_SetFilter(b.shape, filterFor(e.solid));
        if (e.w != l.w || e.h != l.h) {
            const b2Polygon box = b2MakeBox(float(e.w / 2), float(e.h / 2));
            b2Shape_SetPolygon(b.shape, &box);
        }
        if (e.mass != l.mass || e.w != l.w || e.h != l.h || kind != l.kind)
            b2Shape_SetDensity(b.shape, densityFor(e), true);
        if (e.friction != l.friction)
            b2Shape_SetFriction(b.shape, float(DefaultFriction * std::max(0.0, e.friction)));
        if (e.bounciness != l.bounciness)
            b2Shape_SetRestitution(b.shape, float(std::max(0.0, e.bounciness)));
        if (e.gravityScale != l.gravityScale)
            b2Body_SetGravityScale(b.body, float(e.gravityScale));
        if (e.lockRotation != l.lockRotation)
            b2Body_SetFixedRotation(b.body, e.lockRotation);
        if (e.x != l.x || e.y != l.y || e.rotation != l.rotation || e.w != l.w || e.h != l.h)
            b2Body_SetTransform(b.body, centreOf(e), b2MakeRot(float(e.rotation * Deg)));
        if (kind != Kind::Static) {
            if (e.vx != l.vx || e.vy != l.vy)
                b2Body_SetLinearVelocity(b.body, {float(e.vx + l.groundVx), float(e.vy)});
            if (e.angularVelocity != l.angularVelocity)
                b2Body_SetAngularVelocity(b.body, float(e.angularVelocity * Deg));
        }
        if (kind == Kind::Dynamic && (e.x != l.x || e.y != l.y || e.rotation != l.rotation))
            b2Body_SetAwake(b.body, true);
        if ((kind == Kind::Static || l.kind == Kind::Static)
            && (kind != l.kind || e.x != l.x || e.y != l.y || e.rotation != l.rotation || e.w != l.w || e.h != l.h))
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
        b2Polygon poly;
        b2Transform end;
        const Impl* impl;
        b2Vec2 down;
        float depth = 0;
    };

    static bool endOverlap(b2ShapeId shape, void* context)
    {
        auto* c = static_cast<EndCheck*>(context);
        const b2BodyId other = b2Shape_GetBody(shape);
        if (B2_ID_EQUALS(other, c->self) || b2Shape_IsSensor(shape) || b2Shape_GetType(shape) != b2_polygonShape
            || c->impl->jointedWithoutCollision(c->self, other)
            || b2Dot(b2Body_GetLinearVelocity(other), c->down) > 0)   // a floor moving away
            return true;
        const b2Polygon them = b2Shape_GetPolygon(shape);
        const b2Manifold m = b2CollidePolygons(&c->poly, c->end, &them, b2Body_GetTransform(other));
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
        if (B2_ID_EQUALS(other, c->self) || c->impl->jointedWithoutCollision(c->self, other))
            return -1;
        // fraction 0 = already touching it. If it's underneath (the body is
        // standing on it), nothing beyond it matters: the cast would otherwise
        // go straight through a thin pad to the floor below. A wall it is
        // sliding down beside doesn't count.
        if (fraction <= 0) {
            const b2Polygon self = b2Shape_GetPolygon(c->shape);
            const b2Polygon them = b2Shape_GetPolygon(shape);
            const b2Manifold m = b2CollidePolygons(&self, b2Body_GetTransform(c->self), &them,
                                                   b2Body_GetTransform(other));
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
            if (b.last.kind != Kind::Dynamic || !b2Body_IsAwake(b.body))
                continue;
            const b2Vec2 v = b2Body_GetLinearVelocity(b.body);
            const float gs = b2Body_GetGravityScale(b.body);
            const b2Vec2 travel = b2MulAdd(b2MulSV(dt, v), gs * gravityTravel, g);
            // Box2D's own contacts catch anything within 1 px; only falls matter.
            if (b2Length(travel) < 1 || b2Dot(travel, down) <= 0)
                continue;

            const b2Polygon poly = b2Shape_GetPolygon(b.shape);
            const b2Transform xf = b2Body_GetTransform(b.body);
            const b2ShapeProxy proxy = b2MakeOffsetProxy(poly.vertices, poly.count, poly.radius, xf.p, xf.q);
            const b2Filter f = b2Shape_GetFilter(b.shape);
            b2QueryFilter qf = b2DefaultQueryFilter();
            qf.categoryBits = f.categoryBits;
            qf.maskBits = f.maskBits;

            LandingCast cast{b.body, b.shape, this, down, b2Length(travel), dt};
            b2World_CastShape(world, &proxy, travel, qf, &landingHit, &cast);
            if (cast.distance < 0 && cast.sideHit) {
                // Grazed a corner: if it would end up in a floor's top, land it
                // on top, keeping its sideways travel.
                EndCheck end{b.body, poly, {b2Add(xf.p, travel), xf.q}, this, down};
                b2AABB box = b2ComputePolygonAABB(&poly, end.end);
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

    // 4. Simulate.
    if (dt > 0) {
        d->refreshEdges();
        const std::vector<Impl::Held> held = d->holdLandings(float(dt));
        b2World_Step(d->world, float(dt), 4);
        d->releaseLandings(held, float(dt));
    }

    // 5. Write the results back.
    for (auto& [id, b] : d->bodies) {
        if (b.last.kind == Kind::Static)
            continue;
        Entity* e = world.find(id);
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
    b2Body_ApplyForce(body, vec(force), at ? vec(*at) : b2Body_GetWorldCenterOfMass(body), true);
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
    b2Body_ApplyTorque(body, float(torque), true);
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
    d->joints[handle] = {joint, kind, a, b};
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
