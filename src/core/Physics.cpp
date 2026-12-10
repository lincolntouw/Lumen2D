#include "core/Physics.h"

#include <QTransform>

#include <algorithm>
#include <cmath>

namespace lumen::physics {
namespace {

// The hitbox, unrotated, grown by `inflate` on every side.
QRectF box(const Entity& e, double inflate = 0)
{
    return hitboxRect(e).adjusted(-inflate, -inflate, inflate, inflate);
}

// Separating axis test for two convex polygons. Touching edges don't count.
bool convexOverlap(const QPolygonF& a, const QPolygonF& b)
{
    for (const QPolygonF* poly : {&a, &b}) {
        const int n = int(poly->size());
        for (int i = 0; i < n; ++i) {
            const QPointF edge = (*poly)[(i + 1) % n] - (*poly)[i];
            const QPointF axis(-edge.y(), edge.x());
            if (axis.isNull())
                continue;
            auto project = [&axis](const QPolygonF& p, double& lo, double& hi) {
                lo = hi = QPointF::dotProduct(p[0], axis);
                for (const QPointF& pt : p) {
                    const double d = QPointF::dotProduct(pt, axis);
                    lo = std::min(lo, d);
                    hi = std::max(hi, d);
                }
            };
            double aLo, aHi, bLo, bHi;
            project(a, aLo, aHi);
            project(b, bLo, bHi);
            const double eps = 1e-9 * std::max(1.0, std::abs(aHi) + std::abs(bHi));
            if (aHi <= bLo + eps || bHi <= aLo + eps)
                return false;   // found a gap
        }
    }
    return true;
}

bool strictOverlap(const QRectF& a, const QRectF& b)
{
    return a.left() < b.right() && b.left() < a.right() && a.top() < b.bottom() && b.top() < a.bottom();
}

std::vector<const Entity*> topmostFirst(std::vector<const Entity*> list)
{
    std::stable_sort(list.begin(), list.end(), [](const Entity* a, const Entity* b) {
        return a->z != b->z ? a->z > b->z : a->id > b->id;
    });
    return list;
}

double cross(QPointF o, QPointF a, QPointF b)
{
    return (a.x() - o.x()) * (b.y() - o.y()) - (a.y() - o.y()) * (b.x() - o.x());
}

// The convex hull of `points` (fractions) scaled to a w x h box centred on 0,0.
QPolygonF hullOf(const QList<QPointF>& points, double width, double height);

QPolygonF outlineOf(const Entity& e, double w, double h, int circleSegments)
{
    if (e.shape == EntityShape::Circle) {
        const double r = std::max(0.0, std::min(w, h) / 2);
        QPolygonF poly;
        for (int i = 0; i < circleSegments; ++i) {
            const double a = 2 * 3.14159265358979323846 * i / circleSegments;
            poly << QPointF(r * std::cos(a), r * std::sin(a));
        }
        return poly;
    }
    if (e.shape == EntityShape::Polygon) {
        const QPolygonF hull = hullOf(e.points, w, h);
        if (!hull.isEmpty())
            return hull;
    }
    return QPolygonF({QPointF(-w / 2, -h / 2), QPointF(w / 2, -h / 2), QPointF(w / 2, h / 2), QPointF(-w / 2, h / 2)});
}

// Holds the hitbox at any rotation: for quickly skipping things far away.
QRectF bounds(const Entity& e)
{
    const QRectF r = hitboxRect(e);
    if (e.rotation == 0)
        return r.adjusted(-0.5, -0.5, 0.5, 0.5);
    const QPointF c(e.x + e.w / 2, e.y + e.h / 2);   // it turns around the box centre
    const double far = std::hypot(std::max(std::abs(r.left() - c.x()), std::abs(r.right() - c.x())),
                                  std::max(std::abs(r.top() - c.y()), std::abs(r.bottom() - c.y()))) + 0.5;
    return QRectF(c - QPointF(far, far), QSizeF(2 * far, 2 * far));
}

bool isBoxLike(const Entity& e) { return e.shape == EntityShape::Box || (e.shape == EntityShape::Polygon && polygonHull(e).isEmpty()); }

QPolygonF hullOf(const QList<QPointF>& points, double width, double height)
{
    if (points.size() < 3)
        return {};
    std::vector<QPointF> p;
    for (const QPointF& f : points)
        p.push_back(QPointF((f.x() - 0.5) * width, (f.y() - 0.5) * height));
    std::sort(p.begin(), p.end(), [](QPointF a, QPointF b) { return a.x() != b.x() ? a.x() < b.x() : a.y() < b.y(); });
    // Andrew's monotone chain.
    std::vector<QPointF> h(2 * p.size());
    size_t k = 0;
    for (size_t i = 0; i < p.size(); ++i) {
        while (k >= 2 && cross(h[k - 2], h[k - 1], p[i]) <= 1e-9) --k;
        h[k++] = p[i];
    }
    for (size_t i = p.size() - 1, t = k + 1; i > 0; --i) {
        while (k >= t && cross(h[k - 2], h[k - 1], p[i - 1]) <= 1e-9) --k;
        h[k++] = p[i - 1];
    }
    h.resize(k > 0 ? k - 1 : 0);
    if (h.size() < 3)
        return {};
    // Area too small to be a shape (all points in a line, or a box of size 0).
    double area = 0;
    for (size_t i = 0; i < h.size(); ++i)
        area += cross(QPointF(), h[i], h[(i + 1) % h.size()]);
    if (std::abs(area) < 0.5)
        return {};
    return QPolygonF(QList<QPointF>(h.begin(), h.end()));
}

} // namespace

double circleRadius(const Entity& e) { return std::max(0.0, std::min(e.w, e.h) / 2); }

QPolygonF polygonHull(const Entity& e) { return hullOf(e.points, e.w, e.h); }

QPolygonF localOutline(const Entity& e, int circleSegments) { return outlineOf(e, e.w, e.h, circleSegments); }

bool hasHitbox(const Entity& e) { return e.hitboxX != 0 || e.hitboxY != 0 || e.hitboxW != 1 || e.hitboxH != 1; }

QRectF hitboxRect(const Entity& e)
{
    if (!hasHitbox(e))
        return QRectF(e.x, e.y, e.w, e.h);
    return QRectF(e.x + e.hitboxX * e.w, e.y + e.hitboxY * e.h, std::max(0.0, e.hitboxW) * e.w, std::max(0.0, e.hitboxH) * e.h);
}

QPointF hitboxOffset(const Entity& e)
{
    return QPointF((e.hitboxX + std::max(0.0, e.hitboxW) / 2 - 0.5) * e.w, (e.hitboxY + std::max(0.0, e.hitboxH) / 2 - 0.5) * e.h);
}

double hitboxRadius(const Entity& e) { return std::max(0.0, std::min(std::max(0.0, e.hitboxW) * e.w, std::max(0.0, e.hitboxH) * e.h) / 2); }

QPolygonF hitboxOutline(const Entity& e, int circleSegments)
{
    if (!hasHitbox(e))
        return localOutline(e, circleSegments);
    QPolygonF poly = outlineOf(e, std::max(0.0, e.hitboxW) * e.w, std::max(0.0, e.hitboxH) * e.h, circleSegments);
    poly.translate(hitboxOffset(e));
    return poly;
}

QPolygonF shape(const Entity& e, double inflate)
{
    QPolygonF poly = hitboxOutline(e);
    if (inflate != 0) {
        const QPointF c = hitboxOffset(e);
        if (isBoxLike(e)) {
            const QRectF r = QRectF(c - QPointF(std::max(0.0, e.hitboxW) * e.w / 2, std::max(0.0, e.hitboxH) * e.h / 2),
                                    QSizeF(std::max(0.0, e.hitboxW) * e.w, std::max(0.0, e.hitboxH) * e.h))
                                 .adjusted(-inflate, -inflate, inflate, inflate);
            poly = QPolygonF({r.topLeft(), r.topRight(), r.bottomRight(), r.bottomLeft()});
        } else {
            // Push every corner out from the centre (close enough for touch slack).
            for (QPointF& p : poly) {
                const QPointF d = p - c;
                const double len = std::hypot(d.x(), d.y());
                if (len > 0)
                    p += d / len * inflate;
            }
        }
    }
    QTransform t;
    t.translate(e.x + e.w / 2, e.y + e.h / 2);
    if (e.rotation != 0)
        t.rotate(e.rotation);
    return t.map(poly);
}

bool overlaps(const Entity& a, const Entity& b, double inflate)
{
    if (a.rotation == 0 && b.rotation == 0 && isBoxLike(a) && isBoxLike(b))
        return strictOverlap(box(a, inflate), box(b));
    return convexOverlap(shape(a, inflate), shape(b));
}

std::vector<const Entity*> query(const GameWorld& world, const QRectF& area)
{
    std::vector<const Entity*> out;
    const bool point = area.width() <= 0 && area.height() <= 0;
    QPolygonF areaPoly(area);
    areaPoly.removeLast();
    for (const auto& [id, e] : world.entities()) {
        if (e.folder || !e.canQuery)
            continue;   // folders only group entities: nothing to hit
        if (point) {
            if (shape(e).containsPoint(area.topLeft(), Qt::OddEvenFill))
                out.push_back(&e);
        } else if (e.rotation == 0 && isBoxLike(e) ? strictOverlap(box(e), area) : convexOverlap(shape(e), areaPoly)) {
            out.push_back(&e);
        }
    }
    return topmostFirst(std::move(out));
}

std::vector<const Entity*> overlapping(const GameWorld& world, const Entity& e, double inflate)
{
    std::vector<const Entity*> out;
    if (e.folder)
        return out;
    const QRectF reach = bounds(e).adjusted(-inflate, -inflate, inflate, inflate);
    for (const auto& [id, other] : world.entities())
        if (id != e.id && !other.folder && other.canQuery && bounds(other).intersects(reach) && overlaps(e, other, inflate))
            out.push_back(&other);
    return topmostFirst(std::move(out));
}

} // namespace lumen::physics
