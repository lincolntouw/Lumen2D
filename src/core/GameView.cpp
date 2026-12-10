#include "core/GameView.h"

#include "core/EntityPainter.h"
#include "core/GameSession.h"
#include "core/Physics.h"
#include "core/PhysicsWorld.h"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QKeyEvent>
#include <QPainter>

#include <cmath>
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

    session->setView(this);   // game.window's widgets (window:add) go on top of the view
    connect(session, &GameSession::ticked, this, qOverload<>(&QWidget::update));
    connect(session, &GameSession::started, this, [this] { m_pixmaps.clear(); m_selEntity = 0; setFocus(); update(); });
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
    setEntityRenderHints(p, world.antialiasing, world.zoom);
    p.scale(world.zoom, world.zoom);
    p.translate(-(world.camera + world.cameraRig.shakeOffset));

    const std::vector<const Entity*> order = world.drawOrder();
    const TextSelection selection{std::min(m_selAnchor, m_selCursor), std::max(m_selAnchor, m_selCursor)};
    auto paint = [&](const Entity* e) {
        const bool shifted = !e->drawOffset.isNull() || e->drawRotationOffset != 0;
        if (shifted) {   // a physics body between two steps (high frame rates)
            p.save();
            const QPointF c(e->x + e->w / 2, e->y + e->h / 2);
            p.translate(c + e->drawOffset);
            p.rotate(e->drawRotationOffset);
            p.translate(-c);
        }
        paintEntity(p, *e, e->image.isEmpty() ? nullptr : &pixmap(e->image), m_session->project().rootDir,
                    e->id == m_selEntity ? &selection : nullptr);
        if (shifted)
            p.restore();
    };
    // Only what's in view (big, infinite worlds). Text can spill out of its
    // box, so entities with text are always drawn.
    const QRectF view(world.camera + world.cameraRig.shakeOffset, QSizeF(width() / world.zoom, height() / world.zoom));
    auto inView = [&view](const Entity* e) {
        if (!e->text.isEmpty())
            return true;
        if (e->rotation == 0)
            return QRectF(e->x, e->y, e->w, e->h).adjusted(-1, -1, 1, 1).intersects(view);
        const double r = std::hypot(e->w, e->h) / 2 + 1;   // any rotation fits in this circle
        const QPointF c(e->x + e->w / 2, e->y + e->h / 2);
        return QRectF(c - QPointF(r, r), QSizeF(2 * r, 2 * r)).intersects(view);
    };
    for (const Entity* e : order) {
        if (e->visible && !e->screenSpace && inView(e))
            paint(e);
    }
    world.particles.paint(p, false);
    p.restore();

    // Screen space (HUD): window pixels, no camera, zoom or shake; always on top.
    p.save();
    setEntityRenderHints(p, world.antialiasing, 1.0);
    for (const Entity* e : order) {
        if (e->visible && e->screenSpace)
            paint(e);
    }
    world.particles.paint(p, true);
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
    const QColor sensorColor("#4dd0e1"), oneWayColor("#aed581");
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
        QPen pen(e.sensor ? sensorColor : color, 1.5);
        if (e.sensor)
            pen.setStyle(Qt::DotLine);    // detects, never blocks
        else if (!e.solid)
            pen.setStyle(Qt::DashLine);   // passes through other non-solid bodies
        p.setPen(pen);

        QTransform t;
        t.scale(zoom, zoom);
        t.translate(-origin.x(), -origin.y());
        t.translate(e.x + e.w / 2, e.y + e.h / 2);
        t.rotate(e.rotation);
        const QPolygonF outline = physics::hitboxOutline(e);   // what collides
        p.drawPolygon(t.map(outline));
        const QPointF hc = physics::hitboxOffset(e);
        if (e.shape == EntityShape::Circle) {   // a spoke, so you can see it roll
            const double r = physics::hitboxRadius(e);
            p.drawLine(t.map(hc), t.map(hc + QPointF(r, 0)));
        }
        if (e.oneWay) {
            // One-way: the solid top edge, thick, with little "up" ticks.
            double top = 0;
            for (const QPointF& pt : outline) top = std::min(top, pt.y());
            p.setPen(QPen(oneWayColor, 3, Qt::SolidLine, Qt::RoundCap));
            const double half = e.shape == EntityShape::Circle ? physics::hitboxRadius(e) * 0.5 : outline.boundingRect().width() / 2;
            p.drawLine(t.map(QPointF(hc.x() - half, top)), t.map(QPointF(hc.x() + half, top)));
            p.setPen(QPen(oneWayColor, 1.5));
            for (double x = hc.x() - half + 8; x < hc.x() + half; x += 16)
                p.drawLine(t.map(QPointF(x, top)), t.map(QPointF(x, top - 5)));
        }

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

    // Contacts: a dot where bodies touch, and the push direction.
    const QColor contactColor("#ff5252"), rayColor("#f48fb1");
    p.setPen(Qt::NoPen);
    for (const PhysicsWorld::DebugContact& c : physics.debugContacts()) {
        const QPointF at = toScreen(c.point);
        p.setPen(QPen(contactColor, 1.5));
        p.drawLine(at, at + c.normal * 12);
        p.setPen(Qt::NoPen);
        p.setBrush(contactColor);
        p.drawEllipse(at, 2.5, 2.5);
        p.setBrush(Qt::NoBrush);
    }

    // Raycasts from scripts last frame: solid up to the hit, faint after it.
    for (const PhysicsWorld::DebugRay& r : physics.debugRays()) {
        const QPointF from = toScreen(r.from), to = toScreen(r.to);
        if (!r.hit) {
            p.setPen(QPen(rayColor, 1, Qt::DashLine));
            p.drawLine(from, to);
            continue;
        }
        const QPointF at = toScreen(r.point);
        p.setPen(QPen(rayColor, 1.5));
        p.drawLine(from, at);
        QColor faint = rayColor;
        faint.setAlpha(70);
        p.setPen(QPen(faint, 1, Qt::DashLine));
        p.drawLine(at, to);
        p.setPen(QPen(rayColor, 1.5));
        p.drawLine(at, at + r.normal * 10);
        p.drawLine(at + QPointF(-3, -3), at + QPointF(3, 3));
        p.drawLine(at + QPointF(-3, 3), at + QPointF(3, -3));
    }

    // Legend, bottom-left.
    struct Item { QColor color; const char* text; };
    const Item items[] = {{staticColor, "solid"}, {anchoredColor, "anchored"}, {movingColor, "moving"},
                          {sleepingColor, "asleep"}, {sensorColor, "sensor"}, {oneWayColor, "one-way"},
                          {QColor("#4fc3f7"), "velocity"}, {QColor("#fff176"), "on ground"},
                          {contactColor, "contact"}, {rayColor, "raycast"}};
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

// ------------------------------------------------------- text selection

QPointF GameView::toLocal(const Entity& e, QPointF screen) const
{
    const GameWorld& w = m_session->world();
    const QPointF world = e.screenSpace ? screen : screen / w.zoom + w.camera + w.cameraRig.shakeOffset;
    QTransform t;
    t.translate(e.x + e.w / 2, e.y + e.h / 2);
    t.rotate(e.rotation);
    return t.inverted().map(world);
}

int GameView::selectableAt(QPointF screen, QPointF* local) const
{
    if (!m_session->isRunning())
        return 0;
    const std::vector<const Entity*> order = m_session->world().drawOrder();
    // Screen-space entities are drawn on top, so they're hit first.
    for (bool screenSpace : {true, false})
        for (auto it = order.rbegin(); it != order.rend(); ++it) {
            const Entity* e = *it;
            if (e->screenSpace != screenSpace || !e->visible || !e->textSelectable || e->text.isEmpty())
                continue;
            const QPointF l = toLocal(*e, screen);
            if (std::abs(l.x()) <= e->w / 2 && std::abs(l.y()) <= e->h / 2) {
                if (local) *local = l;
                return e->id;
            }
        }
    return 0;
}

QString GameView::selectedText() const
{
    const Entity* e = m_selEntity ? const_cast<GameSession*>(m_session)->world().find(m_selEntity) : nullptr;
    if (!e || m_selAnchor == m_selCursor)
        return {};
    const int from = std::clamp(std::min(m_selAnchor, m_selCursor), 0, int(e->text.size()));
    const int to = std::clamp(std::max(m_selAnchor, m_selCursor), 0, int(e->text.size()));
    return e->text.mid(from, to - from);
}

void GameView::mouseDoubleClickEvent(QMouseEvent* e)
{
    QPointF local;
    const int id = e->button() == Qt::LeftButton ? selectableAt(e->position(), &local) : 0;
    const Entity* ent = id ? m_session->world().find(id) : nullptr;
    if (!ent) {
        mousePressEvent(e);
        return;
    }
    // Select the word under the cursor.
    const int pos = entityTextCursorAt(*ent, m_session->project().rootDir, local);
    const QString& t = ent->text;
    auto wordChar = [&](int i) { return i >= 0 && i < t.size() && (t[i].isLetterOrNumber() || t[i] == '_' || t[i] == '\''); };
    int start = std::clamp(pos, 0, int(t.size())), end = start;
    if (!wordChar(start) && wordChar(start - 1))
        --start, --end;   // just after a word: that word
    if (wordChar(start)) {
        while (wordChar(start - 1)) --start;
        while (wordChar(end)) ++end;
    } else if (end < t.size()) {
        ++end;   // a space or symbol: just it
    }
    m_selEntity = id;
    m_selAnchor = start;
    m_selCursor = end;
    m_selecting = false;
    m_session->input().pressMouse(Qt::LeftButton);
    update();
}

void GameView::keyPressEvent(QKeyEvent* e)
{
    if (m_selEntity && e->matches(QKeySequence::Copy)) {
        if (const QString text = selectedText(); !text.isEmpty())
            QApplication::clipboard()->setText(text);
    } else if (m_selEntity && e->matches(QKeySequence::SelectAll)) {
        if (const Entity* ent = m_session->world().find(m_selEntity)) {
            m_selAnchor = 0;
            m_selCursor = int(ent->text.size());
            update();
        }
    } else if (m_selEntity && e->key() == Qt::Key_Escape) {
        m_selEntity = 0;
        update();
    }
    if (!e->isAutoRepeat())
        m_session->input().pressKey(e->key());
    QWidget::keyPressEvent(e);
}

void GameView::keyReleaseEvent(QKeyEvent* e)
{
    if (!e->isAutoRepeat())
        m_session->input().releaseKey(e->key());
    QWidget::keyReleaseEvent(e);
}

void GameView::mousePressEvent(QMouseEvent* e)
{
    setFocus();
    m_session->input().moveMouse(toWorld(e->position()), e->position());
    m_session->input().pressMouse(e->button());
    if (e->button() == Qt::LeftButton) {
        // Start (or clear) a text selection. The game still sees the click.
        QPointF local;
        const int id = selectableAt(e->position(), &local);
        const Entity* ent = id ? m_session->world().find(id) : nullptr;
        if (ent) {
            const int pos = entityTextCursorAt(*ent, m_session->project().rootDir, local);
            if (!(e->modifiers() & Qt::ShiftModifier) || id != m_selEntity)
                m_selAnchor = pos;
            m_selCursor = pos;
            m_selEntity = id;
            m_selecting = true;
        } else if (m_selEntity) {
            m_selEntity = 0;
        }
        update();
    }
    if (m_editorMode && !m_session->isRunning()
        && (e->button() == Qt::MiddleButton || e->button() == Qt::RightButton)) {
        m_panning = true;
        setCursor(Qt::ClosedHandCursor);
    }
    m_lastMouse = e->position();
}

void GameView::mouseReleaseEvent(QMouseEvent* e)
{
    m_session->input().releaseMouse(e->button());
    if (e->button() == Qt::LeftButton)
        m_selecting = false;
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
    if (m_selecting) {
        const Entity* ent = m_session->world().find(m_selEntity);
        if (ent) {
            const int pos = entityTextCursorAt(*ent, m_session->project().rootDir, toLocal(*ent, e->position()));
            if (pos != m_selCursor) {
                m_selCursor = pos;
                update();
            }
        } else {
            m_selecting = false;
        }
    } else if (!m_panning) {
        // An I-beam over text that can be selected.
        const bool overText = selectableAt(e->position(), nullptr) != 0;
        if (overText != (cursor().shape() == Qt::IBeamCursor))
            overText ? setCursor(Qt::IBeamCursor) : unsetCursor();
    }
    m_lastMouse = e->position();
    m_session->input().moveMouse(toWorld(e->position()), e->position());
}

void GameView::wheelEvent(QWheelEvent* e)
{
    if (m_session->isRunning()) {   // the game's: input.wheelScrolled / wheelDelta
        m_session->input().scroll(e->angleDelta().y() / 120.0);
        return;
    }
    if (!m_editorMode)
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
