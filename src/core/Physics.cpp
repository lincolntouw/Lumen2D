#include "core/Physics.h"

#include <QTransform>

#include <algorithm>
#include <cmath>

namespace lumen::physics {
namespace {

QRectF box(const Entity& e, double inflate = 0)
{
    return QRectF(e.x - inflate, e.y - inflate, e.w + 2 * inflate, e.h + 2 * inflate);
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

} // namespace

QPolygonF shape(const Entity& e, double inflate)
{
    const QRectF r = box(e, inflate);
    QPolygonF poly(r);
    poly.removeLast();   // QPolygonF(QRectF) repeats the first corner
    if (e.rotation == 0)
        return poly;
    QTransform t;
    t.translate(e.x + e.w / 2, e.y + e.h / 2);
    t.rotate(e.rotation);
    t.translate(-(e.x + e.w / 2), -(e.y + e.h / 2));
    return t.map(poly);
}

bool overlaps(const Entity& a, const Entity& b, double inflate)
{
    if (a.rotation == 0 && b.rotation == 0)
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
        if (e.folder)
            continue;   // folders only group entities: nothing to hit
        if (point) {
            if (shape(e).containsPoint(area.topLeft(), Qt::OddEvenFill))
                out.push_back(&e);
        } else if (e.rotation == 0 ? strictOverlap(box(e), area) : convexOverlap(shape(e), areaPoly)) {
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
    for (const auto& [id, other] : world.entities())
        if (id != e.id && !other.folder && overlaps(e, other, inflate))
            out.push_back(&other);
    return topmostFirst(std::move(out));
}

} // namespace lumen::physics
