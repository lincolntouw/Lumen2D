#include "SceneView.h"

#include "core/EntityPainter.h"
#include "core/Physics.h"
#include "core/Theme.h"

#include <QContextMenuEvent>
#include <QDir>
#include <QFileInfo>
#include <QKeyEvent>
#include <QMimeData>
#include <QPainter>
#include <QSet>
#include <QTransform>
#include <QVariantAnimation>
#include <QWheelEvent>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <numeric>

namespace lumen {

namespace {

constexpr double HandleSize = 8;        // screen pixels
constexpr double RotateHandleGap = 26;  // screen pixels above the selection
constexpr double RotateSnap = 15;       // degrees

bool isImageFile(const QString& path)
{
    static const QStringList exts = {"png", "jpg", "jpeg", "bmp", "gif", "svg"};
    return exts.contains(QFileInfo(path).suffix().toLower());
}

// Entity local coordinates (centre origin, rotated) -> world.
QTransform localToWorld(const Entity& e)
{
    QTransform t;
    t.translate(e.x + e.w / 2, e.y + e.h / 2);
    t.rotate(e.rotation);
    return t;
}

QPolygonF outlineOf(const Entity& e)
{
    return localToWorld(e).map(QPolygonF(QRectF(-e.w / 2, -e.h / 2, e.w, e.h)));
}

double angleOf(const QPointF& v) { return qRadiansToDegrees(std::atan2(v.y(), v.x())); }

} // namespace

SceneView::SceneView(Scene* scene, QWidget* parent)
    : QWidget(parent)
    , m_scene(scene)
{
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAcceptDrops(true);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMinimumSize(200, 150);
}

Entity* SceneView::entity(int id)
{
    const int i = m_scene->indexOf(id);
    return i < 0 ? nullptr : &m_scene->entities[size_t(i)];
}

const Entity* SceneView::entity(int id) const
{
    const int i = m_scene->indexOf(id);
    return i < 0 ? nullptr : &m_scene->entities[size_t(i)];
}

void SceneView::setSelection(const QList<int>& ids)
{
    QList<int> clean;
    for (int id : ids)
        if (entity(id) && !clean.contains(id))
            clean.append(id);
    if (clean == m_selection)
        return;
    m_selection = clean;
    update();
    emit selectionChanged();
}

void SceneView::dropMissingFromSelection()
{
    setSelection(m_selection);
}

QList<int> SceneView::selectionWithDescendants() const
{
    // Tree order: a parent comes before its children, so one pass is enough.
    QSet<int> in(m_selection.begin(), m_selection.end());
    QList<int> out;
    for (const Entity& e : m_scene->entities)
        if (in.contains(e.id) || in.contains(e.parent)) {
            in.insert(e.id);
            out.append(e.id);
        }
    return out;
}

QPointF SceneView::viewCentre() const
{
    return toWorld(QPointF(width() / 2.0, height() / 2.0));
}

QPointF SceneView::mouseWorld() const
{
    const QPoint local = mapFromGlobal(QCursor::pos());
    return rect().contains(local) ? toWorld(local) : viewCentre();
}

void SceneView::frameAll()
{
    QRectF b(QPointF(0, 0), QSizeF(m_gameSize));   // always include the game screen
    for (const Entity& e : m_scene->entities)
        if (!e.folder)
            b |= outlineOf(e).boundingRect();
    frameRect(b);
}

void SceneView::frameSelection()
{
    const QRectF b = bounds(m_selection);
    if (m_selection.isEmpty() || !b.isValid())
        frameAll();
    else
        frameRect(b);
}

void SceneView::frameRect(QRectF b)
{
    // Leave a margin, and don't zoom in absurdly far on tiny things.
    const double margin = std::max(40.0, std::max(b.width(), b.height()) * 0.15);
    b.adjust(-margin, -margin, margin, margin);
    if (width() <= 0 || height() <= 0)
        return;
    const double zoom = std::clamp(std::min(width() / b.width(), height() / b.height()), 0.05, 4.0);
    const QPointF centre = b.center();

    const double startZoom = m_zoom;
    const QPointF startCentre = viewCentre();
    if (!m_frameAnim) {
        m_frameAnim = new QVariantAnimation(this);
        m_frameAnim->setDuration(180);
        m_frameAnim->setEasingCurve(QEasingCurve::OutCubic);
    }
    m_frameAnim->stop();
    m_frameAnim->disconnect(this);
    m_frameAnim->setStartValue(0.0);
    m_frameAnim->setEndValue(1.0);
    connect(m_frameAnim, &QVariantAnimation::valueChanged, this, [=](const QVariant& v) {
        const double t = v.toDouble();
        // Zoom geometrically so it feels even, and keep the centre moving straight.
        m_zoom = startZoom * std::pow(zoom / startZoom, t);
        const QPointF c = startCentre + (centre - startCentre) * t;
        m_camera = c - QPointF(width(), height()) / (2 * m_zoom);
        update();
    });
    if (!isVisible()) {   // nothing to animate (e.g. right after opening)
        m_zoom = zoom;
        m_camera = centre - QPointF(width(), height()) / (2 * m_zoom);
        update();
        return;
    }
    m_frameAnim->start();
}

const QPixmap* SceneView::pixmap(const QString& relativePath)
{
    if (relativePath.isEmpty())
        return nullptr;
    auto it = m_pixmaps.find(relativePath);
    if (it == m_pixmaps.end())
        it = m_pixmaps.insert(relativePath, QPixmap(QDir(m_root).filePath(relativePath)));
    return &*it;
}

// ---------------------------------------------------------------- geometry

int SceneView::entityAt(const QPointF& world) const
{
    // Same order as the game draws: by z, then file order. Topmost = last.
    std::vector<int> order(m_scene->entities.size());
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [this](int a, int b) {
        return m_scene->entities[size_t(a)].z < m_scene->entities[size_t(b)].z;
    });
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        const Entity& e = m_scene->entities[size_t(*it)];
        if (e.folder)
            continue;
        const QPointF local = localToWorld(e).inverted().map(world);
        if (std::abs(local.x()) <= e.w / 2 && std::abs(local.y()) <= e.h / 2)
            return e.id;
    }
    return 0;
}

QPointF SceneView::corner(const Entity& e, int i) const
{
    const double sx = (i == 1 || i == 2) ? 1 : -1;   // 0 TL, 1 TR, 2 BR, 3 BL
    const double sy = (i >= 2) ? 1 : -1;
    return localToWorld(e).map(QPointF(sx * e.w / 2, sy * e.h / 2));
}

int SceneView::resizable() const
{
    if (m_selection.size() != 1)
        return 0;
    const Entity* e = entity(m_selection.first());
    return e && !e->folder ? e->id : 0;
}

int SceneView::handleAt(const QPointF& screen) const
{
    const Entity* e = entity(resizable());
    if (!e)
        return -1;
    for (int i = 0; i < 4; ++i)
        if (QLineF(toScreen(corner(*e, i)), screen).length() <= HandleSize)
            return i;
    return -1;
}

QRectF SceneView::bounds(const QList<int>& ids) const
{
    QSet<int> in(ids.begin(), ids.end());
    QRectF b;
    for (const Entity& e : m_scene->entities) {
        if (!in.contains(e.id) && !in.contains(e.parent))
            continue;
        in.insert(e.id);
        if (!e.folder)
            b = b.isNull() ? outlineOf(e).boundingRect() : b | outlineOf(e).boundingRect();
    }
    return b;
}

QPointF SceneView::rotateHandlePos() const
{
    const QRectF b = bounds(m_selection);
    return toScreen(QPointF(b.center().x(), b.top())) - QPointF(0, RotateHandleGap);
}

bool SceneView::onRotateHandle(const QPointF& screen) const
{
    return !bounds(m_selection).isNull() && QLineF(rotateHandlePos(), screen).length() <= HandleSize;
}

double SceneView::snapValue(double v, bool snapOn) const
{
    return snapOn && gridStep > 0 ? std::round(v / gridStep) * gridStep : v;
}

void SceneView::rotateSelection(double degrees)
{
    const QRectF b = bounds(m_selection);
    if (b.isNull())
        return;
    emit aboutToEdit();
    const QPointF pivot = b.center();
    QTransform turn;
    turn.translate(pivot.x(), pivot.y());
    turn.rotate(degrees);
    turn.translate(-pivot.x(), -pivot.y());
    for (int id : selectionWithDescendants()) {
        Entity* e = entity(id);
        const QPointF c = turn.map(QPointF(e->x + e->w / 2, e->y + e->h / 2));
        e->x = c.x() - e->w / 2;
        e->y = c.y() - e->h / 2;
        e->rotation = std::fmod(e->rotation + degrees, 360.0);
    }
    update();
    emit edited();
}

// ---------------------------------------------------------------- painting

void SceneView::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.fillRect(rect(), m_background);
    if (showGrid)
        paintGrid(p, size(), m_camera, m_zoom, gridStep * (m_zoom < 0.5 ? 4 : 1));

    // The game window at the origin (what the player sees with the camera at 0,0).
    const QRectF screenRect(toScreen(QPointF(0, 0)), QSizeF(m_gameSize) * m_zoom);
    p.setPen(QPen(QColor(255, 255, 255, 70), 1, Qt::DashLine));
    p.drawRect(screenRect);
    p.drawText(screenRect.topLeft() + QPointF(4, -4), QStringLiteral("game screen %1 x %2")
                                                          .arg(m_gameSize.width()).arg(m_gameSize.height()));

    paintEntities(p);
    paintSelection(p);
    paintJoints(p);
    paintHandles(p);
    paintOverlay(p);
}

// The entities, in world space, by draw order.
void SceneView::paintEntities(QPainter& p)
{
    p.save();
    setEntityRenderHints(p, m_antialiasing, m_zoom);
    p.scale(m_zoom, m_zoom);
    p.translate(-m_camera);
    std::vector<int> order(m_scene->entities.size());
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [this](int a, int b) {
        return m_scene->entities[size_t(a)].z < m_scene->entities[size_t(b)].z;
    });
    for (int i : order) {
        const Entity& e = m_scene->entities[size_t(i)];
        if (e.folder)
            continue;
        p.setOpacity(e.visible ? 1.0 : 0.25);   // hidden entities stay faintly visible in the editor
        paintEntity(p, e, pixmap(e.image), m_root);
    }
    p.setOpacity(1.0);
    p.restore();

}

// Outlines in screen space, so lines stay 1-2px at any zoom: hover, selection,
// and the children that move along with it.
void SceneView::paintSelection(QPainter& p)
{
    const theme::Colors& colors = theme::colors();
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(Qt::NoBrush);
    auto outline = [&](const Entity& e, const QPen& pen) {
        QPolygonF poly;
        for (int i = 0; i < 4; ++i)
            poly << toScreen(corner(e, i));
        p.setPen(pen);
        p.drawPolygon(poly);
    };
    const QList<int> moving = selectionWithDescendants();
    if (const Entity* h = entity(m_hovered); h && !moving.contains(m_hovered))
        outline(*h, QPen(QColor(255, 255, 255, 110), 1));

    // Children of selected entities: faint, so you can see what moves along.
    QColor faint = colors.accent;
    faint.setAlpha(110);
    for (int id : moving)
        if (const Entity* e = entity(id); e && !e->folder && !m_selection.contains(id))
            outline(*e, QPen(faint, 1, Qt::DashLine));
    for (int id : m_selection) {
        const Entity* e = entity(id);
        if (!e)
            continue;
        if (e->folder) {
            const QRectF b = bounds({id});
            if (!b.isNull()) {
                p.setPen(QPen(colors.accent, 1.5, Qt::DashLine));
                p.drawRect(QRectF(toScreen(b.topLeft()), toScreen(b.bottomRight())).adjusted(-3, -3, 3, 3));
            }
        } else {
            outline(*e, QPen(colors.accent, 2));
            if (physics::hasHitbox(*e) && (e->solid || e->physics || e->anchored || e->sensor)) {
                // What collides: the hitbox, dashed orange.
                QPolygonF hit = localToWorld(*e).map(physics::hitboxOutline(*e));
                for (QPointF& pt : hit)
                    pt = toScreen(pt);
                p.setPen(QPen(QColor("#ffb74d"), 1.5, Qt::DashLine));
                p.drawPolygon(hit);
            }
        }
    }

}

// Resize handles (one entity), the rotate handle and the selection's label.
void SceneView::paintHandles(QPainter& p)
{
    const theme::Colors& colors = theme::colors();
    if (const Entity* e = entity(resizable())) {
        p.setBrush(Qt::white);
        p.setPen(QPen(colors.accent, 1.5));
        for (int i = 0; i < 4; ++i) {
            const QPointF c = toScreen(corner(*e, i));
            p.drawRect(QRectF(c.x() - HandleSize / 2, c.y() - HandleSize / 2, HandleSize, HandleSize));
        }
    }
    const QRectF selBounds = bounds(m_selection);
    if (!selBounds.isNull()) {
        const QPointF handle = rotateHandlePos();
        p.setPen(QPen(colors.accent, 1.5));
        p.drawLine(handle + QPointF(0, HandleSize / 2), toScreen(QPointF(selBounds.center().x(), selBounds.top())));
        p.setBrush(Qt::white);
        p.drawEllipse(handle, HandleSize / 2 + 1, HandleSize / 2 + 1);
        p.setBrush(Qt::NoBrush);

        QString label;
        if (m_selection.size() == 1) {
            const Entity* e = entity(m_selection.first());
            label = e->folder ? QStringLiteral("%1   (folder)").arg(e->name)
                              : QStringLiteral("%1   %2 x %3").arg(e->name).arg(e->w).arg(e->h);
            if (!e->folder && std::fmod(e->rotation, 360.0) != 0)
                label += QStringLiteral("   %1°").arg(std::round(e->rotation * 10) / 10);
        } else {
            label = QStringLiteral("%1 selected").arg(m_selection.size());
        }
        p.setPen(Qt::white);
        p.drawText(toScreen(selBounds.bottomLeft()) + QPointF(0, 16), label);
    }

}

// Joints, in screen space: like the game's physics overlay, the selected one
// in the accent colour with square handles to drag.
void SceneView::paintJoints(QPainter& p)
{
    if (m_scene->joints.empty())
        return;
    const theme::Colors& colors = theme::colors();
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    for (const SceneJoint& j : m_scene->joints) {
        const bool selected = j.id == m_selectedJoint;
        const QPointF a = toScreen(m_scene->jointPointA(j)), b = toScreen(m_scene->jointPointB(j));
        const QColor main = selected ? colors.accent : (j.twoPoints() ? QColor("#ffee58") : QColor("#ef5350"));
        const double width = selected ? 2.5 : 1.5;
        // Faint lines to the centres of what it holds, so you can see what's joined.
        QColor faint = main;
        faint.setAlpha(90);
        p.setPen(QPen(faint, 1, Qt::DotLine));
        if (const int ia = m_scene->indexOf(j.a); ia >= 0) {
            const Entity& e = m_scene->entities[size_t(ia)];
            p.drawLine(a, toScreen(QPointF(e.x + e.w / 2, e.y + e.h / 2)));
        }
        if (const int ib = m_scene->indexOf(j.b); j.b && ib >= 0) {
            const Entity& e = m_scene->entities[size_t(ib)];
            p.drawLine(b, toScreen(QPointF(e.x + e.w / 2, e.y + e.h / 2)));
        }
        p.setBrush(Qt::NoBrush);
        switch (j.kind) {
        case PhysicsWorld::JointKind::Hinge:
            p.setPen(QPen(main, width));
            p.drawEllipse(a, 5, 5);
            p.drawPoint(a);
            break;
        case PhysicsWorld::JointKind::Weld:
            p.setPen(QPen(main, width));
            p.drawRect(QRectF(a - QPointF(4, 4), QSizeF(8, 8)));
            p.drawLine(a - QPointF(4, 4), a + QPointF(4, 4));
            break;
        case PhysicsWorld::JointKind::Rope:
            p.setPen(QPen(main, width, Qt::DashLine));
            p.drawLine(a, b);
            break;
        case PhysicsWorld::JointKind::Spring: {
            p.setPen(QPen(main, width));
            const QLineF line(a, b);
            const QPointF n = line.length() > 0 ? QPointF(-line.dy(), line.dx()) / line.length() * 5 : QPointF();
            QPolygonF zig;
            const int teeth = std::clamp(int(line.length() / 8), 4, 24);
            for (int i = 0; i <= teeth; ++i)
                zig << line.pointAt(double(i) / teeth) + ((i == 0 || i == teeth) ? QPointF() : (i % 2 ? n : -n));
            p.drawPolyline(zig);
            break;
        }
        }
        if (selected) {   // handles
            p.setBrush(Qt::white);
            p.setPen(QPen(colors.accent, 1.5));
            p.drawRect(QRectF(a - QPointF(HandleSize / 2, HandleSize / 2), QSizeF(HandleSize, HandleSize)));
            if (j.twoPoints())
                p.drawRect(QRectF(b - QPointF(HandleSize / 2, HandleSize / 2), QSizeF(HandleSize, HandleSize)));
            p.setPen(Qt::white);
            p.drawText((j.twoPoints() ? (a + b) / 2 : a) + QPointF(10, -10), j.name);
        }
    }
    p.restore();
}

int SceneView::jointAt(const QPointF& screen, int* end) const
{
    constexpr double Reach = 7;   // screen pixels
    auto near = [&](const QPointF& world) { return QLineF(toScreen(world), screen).length() <= Reach; };
    // The selected joint's handles first, then any joint's markers.
    for (int pass = 0; pass < 2; ++pass)
        for (const SceneJoint& j : m_scene->joints) {
            if ((pass == 0) != (j.id == m_selectedJoint))
                continue;
            if (j.twoPoints() && near(m_scene->jointPointB(j))) {
                *end = 1;
                return j.id;
            }
            if (near(m_scene->jointPointA(j))) {
                *end = 0;
                return j.id;
            }
        }
    return 0;
}

// Dragging a joint's handle: where it holds on, as an offset from the
// entity's centre (or a world point for a rope / spring tied to the world).
void SceneView::dragJointAnchor(const QPointF& world, bool snapOn)
{
    const int i = m_scene->jointIndex(m_dragJoint);
    if (i < 0)
        return;
    SceneJoint& j = m_scene->joints[size_t(i)];
    auto snapHalf = [&](double v) { return snapOn ? std::round(v / (gridStep / 2)) * (gridStep / 2) : v; };
    const QPointF at(snapHalf(world.x()), snapHalf(world.y()));
    auto centre = [this](int id) {
        const Entity* e = entity(id);
        return e ? QPointF(e->x + e->w / 2, e->y + e->h / 2) : QPointF();
    };
    if (m_dragJointEnd == 0)
        j.anchorA = at - centre(j.a);
    else
        j.anchorB = j.b ? at - centre(j.b) : at;
    update();
    emit edited();
}

// The box being dragged, the coordinates readout and the empty-scene hint.
void SceneView::paintOverlay(QPainter& p)
{
    const theme::Colors& colors = theme::colors();
    if (m_drag == Drag::Box) {
        const QRectF box = QRectF(m_pressScreen, m_lastScreen).normalized();
        QColor fill = colors.accent;
        fill.setAlpha(40);
        p.setBrush(fill);
        p.setPen(QPen(colors.accent, 1));
        p.drawRect(box);
    }

    // World coordinates under the mouse, and the zoom.
    if (m_mouseInside) {
        const QPointF w = toWorld(m_mouseScreen);
        const QString text = QStringLiteral("x %1   y %2   %3%")
                                 .arg(qRound(w.x())).arg(qRound(w.y())).arg(qRound(m_zoom * 100));
        QFont f = font();
        f.setFamily("Consolas");
        p.setFont(f);
        const QFontMetrics fm(f);
        const QRect box(6, height() - fm.height() - 10, fm.horizontalAdvance(text) + 12, fm.height() + 4);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 140));
        p.drawRoundedRect(box, 3, 3);
        p.setPen(QColor(255, 255, 255, 220));
        p.drawText(box, Qt::AlignCenter, text);
        p.setFont(font());
    }

    if (m_scene->entities.empty()) {
        p.setPen(QColor(255, 255, 255, 120));
        p.drawText(rect(), Qt::AlignCenter,
                   "Empty scene\nAdd an entity with the toolbar above,\nor drop an image from the Explorer here");
    }
}

// ---------------------------------------------------------------- mouse

void SceneView::mousePressEvent(QMouseEvent* e)
{
    if (m_frameAnim)
        m_frameAnim->stop();   // the user takes over
    setFocus();
    m_pressScreen = m_lastScreen = e->position();
    m_pressWorld = toWorld(e->position());
    m_dragStarted = false;

    if (e->button() == Qt::MiddleButton || e->button() == Qt::RightButton) {
        m_drag = Drag::Pan;
        setCursor(Qt::ClosedHandCursor);
        return;
    }
    if (e->button() != Qt::LeftButton)
        return;

    const bool additive = e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier);
    auto snapshotMoving = [this] {
        m_dragStart.clear();
        for (int id : selectionWithDescendants())
            m_dragStart.push_back(*entity(id));
    };

    if (!additive && onRotateHandle(e->position())) {
        m_drag = Drag::Rotate;
        m_pivot = bounds(m_selection).center();
        m_startAngle = angleOf(m_pressWorld - m_pivot);
        snapshotMoving();
        return;
    }
    if (int end = 0; !additive) {
        if (const int joint = jointAt(e->position(), &end)) {
            if (joint != m_selectedJoint)
                emit jointClicked(joint);   // SceneDocument selects it
            m_drag = Drag::JointAnchor;
            m_dragJoint = joint;
            m_dragJointEnd = end;
            return;
        }
    }
    if (const int handle = additive ? -1 : handleAt(e->position()); handle >= 0) {
        m_drag = Drag::Resize;
        m_handle = handle;
        m_dragStart = {*entity(resizable())};
        return;
    }

    const int hit = entityAt(m_pressWorld);
    if (!hit) {
        // Empty space: box select.
        m_drag = Drag::Box;
        m_boxBase = additive ? m_selection : QList<int>{};
        if (!additive) {
            setSelection({});
            if (m_selectedJoint)
                emit jointClicked(0);   // nothing selected now
        }
        return;
    }
    if (e->modifiers() & Qt::ControlModifier) {   // toggle
        QList<int> sel = m_selection;
        if (sel.contains(hit)) sel.removeAll(hit); else sel.append(hit);
        setSelection(sel);
        m_drag = Drag::None;
        return;
    }
    if (e->modifiers() & Qt::ShiftModifier) {
        QList<int> sel = m_selection;
        sel.removeAll(hit);
        sel.append(hit);
        setSelection(sel);
    } else if (!selectionWithDescendants().contains(hit)) {
        setSelection({hit});
    }
    // Dragging something already selected (or inside a selected folder) moves
    // the whole selection.
    m_drag = Drag::Move;
    m_anchor = hit;
    snapshotMoving();
}

void SceneView::leaveEvent(QEvent* e)
{
    m_mouseInside = false;
    update();
    QWidget::leaveEvent(e);
}

void SceneView::mouseMoveEvent(QMouseEvent* e)
{
    const QPointF pos = e->position();
    m_mouseScreen = pos;
    m_mouseInside = true;
    update(QRect(0, height() - 40, 320, 40));   // the coordinates readout
    const QPointF world = toWorld(pos);
    const bool snapOn = snap && !(e->modifiers() & Qt::AltModifier);
    auto startDrag = [this](double threshold, const QPointF& pos) {
        if (m_dragStarted)
            return true;
        if (QLineF(pos, m_pressScreen).length() < threshold)
            return false;   // a click, not a drag (yet)
        emit aboutToEdit();
        m_dragStarted = true;
        return true;
    };

    switch (m_drag) {
    case Drag::Pan:
        m_camera -= (pos - m_lastScreen) / m_zoom;
        update();
        break;

    case Drag::Move:
        if (startDrag(3, pos))
            dragMove(world, snapOn);
        break;

    case Drag::Rotate:
        if (startDrag(2, pos))
            dragRotate(world, snapOn);
        break;

    case Drag::Resize:
        if (startDrag(0, pos))
            dragResize(world, snapOn, e->modifiers() & Qt::ShiftModifier);
        break;

    case Drag::JointAnchor:
        if (startDrag(3, pos))
            dragJointAnchor(world, snapOn);
        break;

    case Drag::Box: {
        const QRectF box = QRectF(m_pressWorld, world).normalized();
        QList<int> sel = m_boxBase;
        for (const Entity& ent : m_scene->entities)
            if (!ent.folder && !sel.contains(ent.id) && outlineOf(ent).boundingRect().intersects(box))
                sel.append(ent.id);
        m_lastScreen = pos;
        setSelection(sel);
        update();
        break;
    }

    case Drag::None:
        updateHover(pos, world);
        break;
    }
    m_lastScreen = pos;
}

// Moving the selection: the grabbed entity snaps to the grid; everything else
// keeps its offset to it.
void SceneView::dragMove(const QPointF& world, bool snapOn)
{
    auto anchor = std::find_if(m_dragStart.begin(), m_dragStart.end(), [this](const Entity& s) { return s.id == m_anchor; });
    QPointF d = world - m_pressWorld;
    if (anchor != m_dragStart.end())
        d = QPointF(snapValue(anchor->x + d.x(), snapOn) - anchor->x, snapValue(anchor->y + d.y(), snapOn) - anchor->y);
    for (const Entity& s : m_dragStart)
        if (Entity* ent = entity(s.id)) {
            ent->x = s.x + d.x();
            ent->y = s.y + d.y();
        }
    update();
    emit edited();
}

// Turning the selection around its centre (15 degree steps with snap on).
void SceneView::dragRotate(const QPointF& world, bool snapOn)
{
    double delta = angleOf(world - m_pivot) - m_startAngle;
    if (snapOn) {
        if (m_dragStart.size() == 1) {   // one entity: land on whole 15 degree angles
            const double target = std::round((m_dragStart[0].rotation + delta) / RotateSnap) * RotateSnap;
            delta = target - m_dragStart[0].rotation;
        } else {
            delta = std::round(delta / RotateSnap) * RotateSnap;
        }
    }
    QTransform turn;
    turn.translate(m_pivot.x(), m_pivot.y());
    turn.rotate(delta);
    turn.translate(-m_pivot.x(), -m_pivot.y());
    for (const Entity& s : m_dragStart)
        if (Entity* ent = entity(s.id)) {
            const QPointF c = turn.map(QPointF(s.x + s.w / 2, s.y + s.h / 2));
            ent->x = c.x() - s.w / 2;
            ent->y = c.y() - s.h / 2;
            double r = std::fmod(s.rotation + delta, 360.0);
            if (r > 180) r -= 360;
            if (r <= -180) r += 360;
            ent->rotation = std::abs(r) < 1e-9 ? 0 : r;
        }
    update();
    emit edited();
}

// Dragging a corner handle of one entity. Works in the entity's local frame as
// it was when the drag began, keeping the opposite corner fixed, so rotated
// entities resize correctly too.
void SceneView::dragResize(const QPointF& world, bool snapOn, bool keepAspect)
{
    if (m_dragStart.empty())
        return;
    const Entity& s = m_dragStart[0];
    const QTransform toLocal = localToWorld(s).inverted();
    QPointF local = toLocal.map(world);
    const double ax = (m_handle == 1 || m_handle == 2) ? -s.w / 2 : s.w / 2;   // anchor = opposite corner
    const double ay = (m_handle >= 2) ? -s.h / 2 : s.h / 2;
    double w = std::max(2.0, snapValue(std::abs(local.x() - ax), snapOn));
    double h = std::max(2.0, snapValue(std::abs(local.y() - ay), snapOn));
    if (keepAspect) {
        const double scale = std::max(w / s.w, h / s.h);
        w = s.w * scale;
        h = s.h * scale;
    }
    const double dirX = (m_handle == 1 || m_handle == 2) ? 1 : -1;
    const double dirY = (m_handle >= 2) ? 1 : -1;
    const QPointF newCentreLocal(ax + dirX * w / 2, ay + dirY * h / 2);
    const QPointF centre = localToWorld(s).map(newCentreLocal);
    if (Entity* ent = entity(s.id)) {
        ent->w = w;
        ent->h = h;
        ent->x = centre.x() - w / 2;
        ent->y = centre.y() - h / 2;
    }
    update();
    emit edited();
}

// No button down: the cursor shape and the hover outline.
void SceneView::updateHover(const QPointF& pos, const QPointF& world)
{
    int end = 0;
    if (jointAt(pos, &end)) {
        setCursor(Qt::PointingHandCursor);
    } else if (onRotateHandle(pos)) {
        setCursor(Qt::CrossCursor);
    } else if (const int handle = handleAt(pos); handle >= 0) {
        setCursor(handle == 0 || handle == 2 ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor);
    } else {
        const int hover = entityAt(world);
        setCursor(hover ? Qt::SizeAllCursor : Qt::ArrowCursor);
        if (hover != m_hovered) {
            m_hovered = hover;
            update();
        }
    }
}

void SceneView::mouseReleaseEvent(QMouseEvent* e)
{
    if (m_drag == Drag::Pan) {
        unsetCursor();
        // A right click (not a drag): the context menu, for what's under the mouse.
        if (e->button() == Qt::RightButton && QLineF(e->position(), m_pressScreen).length() < 3) {
            const int hit = entityAt(toWorld(e->position()));
            if (hit && !selectionWithDescendants().contains(hit))
                setSelection({hit});
            emit contextMenuRequested(e->globalPosition().toPoint());
        }
    }
    const bool wasBox = m_drag == Drag::Box;
    m_drag = Drag::None;
    m_dragStarted = false;
    m_dragStart.clear();
    if (wasBox)
        update();
}

void SceneView::contextMenuEvent(QContextMenuEvent* e)
{
    e->accept();   // shown from mouseReleaseEvent (right-drag pans)
}

void SceneView::wheelEvent(QWheelEvent* e)
{
    const QPointF before = toWorld(e->position());
    if (m_frameAnim)
        m_frameAnim->stop();
    const double factor = e->angleDelta().y() > 0 ? 1.15 : 1 / 1.15;
    m_zoom = std::clamp(m_zoom * factor, 0.05, 8.0);
    m_camera += before - toWorld(e->position());
    update();
}

void SceneView::keyPressEvent(QKeyEvent* e)
{
    if (!m_selection.isEmpty()) {
        const double step = (e->modifiers() & Qt::ShiftModifier) ? gridStep : 1;
        QPointF d;
        switch (e->key()) {
        case Qt::Key_Left:  d = {-step, 0}; break;
        case Qt::Key_Right: d = {step, 0}; break;
        case Qt::Key_Up:    d = {0, -step}; break;
        case Qt::Key_Down:  d = {0, step}; break;
        case Qt::Key_Delete:
        case Qt::Key_Backspace:
            emit deleteRequested();
            return;
        case Qt::Key_Escape:
            setSelection({});
            return;
        default:
            break;
        }
        if (!d.isNull()) {
            emit aboutToEdit();
            for (int id : selectionWithDescendants())
                if (Entity* ent = entity(id)) {
                    ent->x += d.x();
                    ent->y += d.y();
                }
            update();
            emit edited();
            return;
        }
    }
    if (e->key() == Qt::Key_F && !(e->modifiers() & (Qt::ControlModifier | Qt::AltModifier))) {
        if (e->modifiers() & Qt::ShiftModifier)
            frameAll();
        else
            frameSelection();
        return;
    }
    QWidget::keyPressEvent(e);
}

// ---------------------------------------------------------------- drag & drop

void SceneView::dragEnterEvent(QDragEnterEvent* e)
{
    for (const QUrl& url : e->mimeData()->urls())
        if (url.isLocalFile() && isImageFile(url.toLocalFile())) {
            e->acceptProposedAction();
            return;
        }
}

void SceneView::dropEvent(QDropEvent* e)
{
    QPointF world = toWorld(e->position());
    for (const QUrl& url : e->mimeData()->urls()) {
        const QString path = url.toLocalFile();
        if (!isImageFile(path))
            continue;
        const QString rel = QDir(m_root).relativeFilePath(path);
        if (rel.startsWith(".."))
            continue;   // only images inside the project can be used by the game
        emit imageDropped(rel, world);
        world += QPointF(16, 16);
    }
    e->acceptProposedAction();
}

} // namespace lumen
