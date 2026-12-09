#include "core/GameView.h"

#include "core/EntityPainter.h"
#include "core/GameSession.h"
#include "core/PhysicsWorld.h"

#include <QDir>
#include <QKeyEvent>
#include <QPainter>
#include <QtMath>

#include <functional>

namespace lumen {

GameView::GameView(GameSession* session, QWidget* parent)
    : QWidget(parent)
    , m_session(session)
{
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMinimumSize(160, 120);

    connect(session, &GameSession::ticked, this, qOverload<>(&QWidget::update));
    connect(session, &GameSession::started, this, [this] { m_pixmaps.clear(); setFocus(); update(); });
    connect(session, &GameSession::stopped, this, qOverload<>(&QWidget::update));
}

QPointF GameView::toWorld(QPointF screen) const
{
    const GameWorld& w = m_session->world();
    return screen / w.zoom + w.camera;
}

const QPixmap& GameView::pixmap(const QString& relativePath)
{
    auto it = m_pixmaps.find(relativePath);
    if (it == m_pixmaps.end()) {
        const QString path = QDir(m_session->project().rootDir).filePath(relativePath);
        it = m_pixmaps.insert(relativePath, QPixmap(path));   // null pixmap if missing
    }
    return *it;
}

void GameView::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    GameWorld& world = m_session->world();
    p.fillRect(rect(), world.background);

    if (m_editorMode && !m_session->isRunning())
        drawGrid(p);

    // World space: camera at top-left, scaled by zoom.
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform, world.zoom < 1.0);
    p.scale(world.zoom, world.zoom);
    p.translate(-(world.camera + world.cameraRig.shakeOffset));

    const std::vector<const Entity*> order = world.drawOrder();
    for (const Entity* e : order) {
        if (e->visible && !e->screenSpace)
            paintEntity(p, *e, e->image.isEmpty() ? nullptr : &pixmap(e->image), m_session->project().rootDir);
    }
    p.restore();

    // Screen space (HUD): window pixels, no camera, zoom or shake; always on top.
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    for (const Entity* e : order) {
        if (e->visible && e->screenSpace)
            paintEntity(p, *e, e->image.isEmpty() ? nullptr : &pixmap(e->image), m_session->project().rootDir);
    }
    p.restore();

    // The Live Explorer's selection (a folder: everything in it).
    if (m_session->isRunning() && m_session->highlightedEntity) {
        std::vector<const Entity*> outlined;
        std::function<void(int)> collect = [&](int id) {
            if (const Entity* e = world.find(id)) {
                if (!e->folder)
                    outlined.push_back(e);
                for (const Entity* c : world.children(id))
                    collect(c->id);
            }
        };
        collect(m_session->highlightedEntity);
        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor("#ffb300"), 2));
        const QPointF origin = world.camera + world.cameraRig.shakeOffset;
        for (const Entity* e : outlined) {
            QTransform t;
            if (!e->screenSpace) {
                t.scale(world.zoom, world.zoom);
                t.translate(-origin.x(), -origin.y());
            }
            t.translate(e->x + e->w / 2, e->y + e->h / 2);
            t.rotate(e->rotation);
            p.drawPolygon(t.map(QPolygonF(QRectF(-e->w / 2, -e->h / 2, e->w, e->h))));
        }
    }

    // Screen-space overlays.
    if (!m_session->isRunning() && !m_idleText.isEmpty()) {
        p.setPen(QColor(255, 255, 255, 140));
        QFont f = font();
        f.setPointSizeF(f.pointSizeF() * 1.3);
        p.setFont(f);
        p.drawText(rect(), Qt::AlignCenter, m_idleText);
        p.setFont(font());
    }
    if (m_session->isPaused()) {
        p.setPen(QColor("#ffd54f"));
        p.drawText(rect().adjusted(0, 8, 0, 0), Qt::AlignHCenter | Qt::AlignTop, "PAUSED");
    }
    if (m_showPhysics)
        drawPhysics(p);
    if (m_showStats)
        drawStats(p);
    if (!m_watermark.isEmpty()) {
        p.setPen(QColor(255, 255, 255, 110));
        p.drawText(rect().adjusted(0, 0, -8, -6), Qt::AlignRight | Qt::AlignBottom, m_watermark);
    }
}

void GameView::drawGrid(QPainter& p)
{
    const GameWorld& w = m_session->world();
    paintGrid(p, size(), w.camera, w.zoom);
}

void GameView::drawStats(QPainter& p)
{
    const QString text = QStringLiteral("FPS %1   entities %2   time %3s")
                             .arg(qRound(m_session->fps()))
                             .arg(m_session->world().entities().size())
                             .arg(m_session->elapsed(), 0, 'f', 1);
    // Top-right, so it doesn't cover a HUD in the usual top-left spot.
    const int w = p.fontMetrics().horizontalAdvance(text) + 16;
    const QRect box(width() - w - 8, 8, w, p.fontMetrics().height() + 8);
    p.fillRect(box, QColor(0, 0, 0, 150));
    p.setPen(QColor("#a5d6a7"));
    p.drawText(box, Qt::AlignCenter, text);
}

void GameView::drawPhysics(QPainter& p)
{
    const GameWorld& world = m_session->world();
    PhysicsWorld& physics = m_session->physics();
    const QPointF origin = world.camera + world.cameraRig.shakeOffset;
    const double zoom = world.zoom;
    auto toScreen = [&](QPointF w) { return (w - origin) * zoom; };

    const QColor staticColor("#66bb6a"), anchoredColor("#ba68c8"), movingColor("#ffa726"), sleepingColor("#9e9e9e");
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(Qt::NoBrush);
    for (const auto& [id, e] : world.entities()) {
        const int state = physics.bodyState(id);
        if (state < 0)
            continue;   // no body: not part of physics
        const QColor color = e.anchored ? anchoredColor
                           : !e.physics ? staticColor
                           : state == 1 ? movingColor : sleepingColor;
        QPen pen(color, 1.5);
        if (!e.solid)
            pen.setStyle(Qt::DashLine);   // passes through other non-solid bodies
        p.setPen(pen);

        QTransform t;
        t.scale(zoom, zoom);
        t.translate(-origin.x(), -origin.y());
        t.translate(e.x + e.w / 2, e.y + e.h / 2);
        t.rotate(e.rotation);
        p.drawPolygon(t.map(QPolygonF(QRectF(-e.w / 2, -e.h / 2, e.w, e.h))));

        const QPointF centre = toScreen(QPointF(e.x + e.w / 2, e.y + e.h / 2));
        if (e.physics || e.anchored) {
            // Velocity: 1/4 second of travel.
            const QPointF v(e.vx * 0.25 * zoom, e.vy * 0.25 * zoom);
            if (std::hypot(v.x(), v.y()) > 2) {
                p.setPen(QPen(QColor("#4fc3f7"), 1.5));
                p.drawLine(centre, centre + v);
                p.setBrush(QColor("#4fc3f7"));
                p.drawEllipse(centre + v, 2.5, 2.5);
                p.setBrush(Qt::NoBrush);
            }
        }
        if (e.onGround) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor("#fff176"));
            p.drawEllipse(toScreen(QPointF(e.x + e.w / 2, e.y + e.h)), 3, 3);
            p.setBrush(Qt::NoBrush);
        }
    }

    // Joints.
    for (const PhysicsWorld::DebugJoint& j : physics.debugJoints()) {
        const QPointF a = toScreen(j.a), b = toScreen(j.b);
        switch (j.kind) {
        case PhysicsWorld::JointKind::Hinge:
            p.setPen(QPen(QColor("#ef5350"), 2));
            p.drawEllipse(a, 4, 4);
            break;
        case PhysicsWorld::JointKind::Rope:
            p.setPen(QPen(QColor("#ffee58"), 1.5, Qt::DashLine));
            p.drawLine(a, b);
            break;
        case PhysicsWorld::JointKind::Spring: {
            // A zigzag between the anchors.
            p.setPen(QPen(QColor("#ffee58"), 1.5));
            const QLineF line(a, b);
            const QPointF n = line.length() > 0 ? QPointF(-line.dy(), line.dx()) / line.length() * 5 : QPointF();
            QPolygonF zig;
            const int teeth = 10;
            for (int i = 0; i <= teeth; ++i)
                zig << line.pointAt(double(i) / teeth) + ((i == 0 || i == teeth) ? QPointF() : (i % 2 ? n : -n));
            p.drawPolyline(zig);
            break;
        }
        case PhysicsWorld::JointKind::Weld:
            p.setPen(QPen(QColor("#ef5350"), 2));
            p.drawRect(QRectF(a - QPointF(3, 3), QSizeF(6, 6)));
            break;
        }
    }

    // Legend, bottom-left.
    struct Item { QColor color; const char* text; };
    const Item items[] = {{staticColor, "solid"}, {anchoredColor, "anchored"}, {movingColor, "moving"},
                          {sleepingColor, "asleep"}, {QColor("#4fc3f7"), "velocity"}, {QColor("#fff176"), "on ground"}};
    const QFontMetrics fm = p.fontMetrics();
    int x = 8;
    const int y = height() - fm.height() - 10;
    int total = 8;
    for (const Item& i : items)
        total += 14 + fm.horizontalAdvance(i.text) + 12;
    p.fillRect(QRect(4, y - 4, total, fm.height() + 8), QColor(0, 0, 0, 150));
    for (const Item& i : items) {
        p.fillRect(QRect(x, y + fm.height() / 2 - 4, 9, 9), i.color);
        x += 14;
        p.setPen(QColor(230, 230, 230));
        p.drawText(QPoint(x, y + fm.ascent()), i.text);
        x += fm.horizontalAdvance(i.text) + 12;
    }
    p.restore();
}

void GameView::resizeEvent(QResizeEvent*)
{
    m_session->setViewportSize(size());
}

void GameView::keyPressEvent(QKeyEvent* e)
{
    if (!e->isAutoRepeat())
        m_session->input().keysDown.insert(e->key());
    QWidget::keyPressEvent(e);
}

void GameView::keyReleaseEvent(QKeyEvent* e)
{
    if (!e->isAutoRepeat())
        m_session->input().keysDown.remove(e->key());
    QWidget::keyReleaseEvent(e);
}

void GameView::mousePressEvent(QMouseEvent* e)
{
    setFocus();
    if (e->button() == Qt::LeftButton)
        m_session->input().mouseDown = true;
    if (m_editorMode && !m_session->isRunning()
        && (e->button() == Qt::MiddleButton || e->button() == Qt::RightButton)) {
        m_panning = true;
        setCursor(Qt::ClosedHandCursor);
    }
    m_lastMouse = e->position();
}

void GameView::mouseReleaseEvent(QMouseEvent* e)
{
    if (e->button() == Qt::LeftButton)
        m_session->input().mouseDown = false;
    if (m_panning) {
        m_panning = false;
        unsetCursor();
    }
}

void GameView::mouseMoveEvent(QMouseEvent* e)
{
    if (m_panning) {
        GameWorld& w = m_session->world();
        w.camera -= (e->position() - m_lastMouse) / w.zoom;
        update();
    }
    m_lastMouse = e->position();
    m_session->input().mouseWorld = toWorld(e->position());
    m_session->input().mouseScreen = e->position();
}

void GameView::wheelEvent(QWheelEvent* e)
{
    if (!m_editorMode || m_session->isRunning())
        return;
    // Zoom around the cursor.
    GameWorld& w = m_session->world();
    const QPointF before = toWorld(e->position());
    const double factor = e->angleDelta().y() > 0 ? 1.15 : 1 / 1.15;
    w.zoom = qBound(0.1, w.zoom * factor, 8.0);
    w.camera += before - toWorld(e->position());
    update();
}

void GameView::focusOutEvent(QFocusEvent*)
{
    m_session->input().clear();   // avoid "stuck" keys when focus leaves
}

} // namespace lumen
