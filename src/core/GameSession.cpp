#include "core/GameSession.h"

#include "core/LogBus.h"
#include "core/LuauRuntime.h"
#include "core/PhysicsWorld.h"
#include "core/Scene.h"

#include <QEvent>
#include <QRandomGenerator>
#include <QResizeEvent>

#include <algorithm>
#include <cmath>

namespace lumen {

GameSession::GameSession(QObject* parent)
    : QObject(parent)
    , m_physics(std::make_unique<PhysicsWorld>())
{
    m_timer.setTimerType(Qt::PreciseTimer);
    m_timer.setInterval(16);
    connect(&m_timer, &QTimer::timeout, this, &GameSession::onFrame);
}

GameSession::~GameSession() = default;

bool GameSession::start(const Project& project)
{
    stop();

    m_project = project;
    m_world.clear();
    m_world.background = project.background;
    m_world.antialiasing = project.antialiasing;
    if (project.destroyFallen)
        m_world.fallenHeight = project.fallenHeight;
    m_physics = std::make_unique<PhysicsWorld>();   // a fresh simulation for every play
    m_input.clear();
    m_elapsed = 0;
    m_fps = 0;
    m_paused = false;

    // The game's own window (game.window).
    closeOwnedWindows();
    m_windows.clear();
    GameWindowState& main = m_windows[MainWindowId];
    main.widget = m_hostWindow;
    main.title = project.name;
    main.size = QSize(project.windowWidth, project.windowHeight);
    main.background = project.background;
    if (m_hostWindow)
        m_hostWindow->installEventFilter(this);

    m_runtime = std::make_unique<LuauRuntime>(this, project.rootDir);
    m_running = true;
    m_clock.start();
    m_lastFrameNs = m_clock.nsecsElapsed();
    if (!m_manualStepping)
        m_timer.start();
    emit started();

    if (!project.startScene.isEmpty()) {
        Scene scene;
        QString error;
        if (Scene::load(project.absolute(project.startScene), &scene, &error)) {
            for (const Entity& props : scene.entities) {
                Entity& e = m_world.spawn();
                const int id = e.id;
                e = props;
                e.id = id;
            }
            log().system(QStringLiteral("Loaded scene %1 (%2 entities)").arg(project.startScene).arg(scene.entities.size()));
        } else {
            log().error(error);
        }
    }

    log().system(QStringLiteral("Running %1").arg(project.mainScript));
    const bool ok = m_runtime->runFile(project.mainScript);
    updateCamera(0);
    emit ticked(0);
    return ok;
}

void GameSession::stop()
{
    if (!m_running)
        return;
    m_timer.stop();
    deleteWidgets();   // first: their signals call into the runtime
    m_runtime.reset();
    closeOwnedWindows();
    if (m_hostWindow)
        m_hostWindow->removeEventFilter(this);
    m_world.clear();
    m_world.background = m_project.background;
    m_world.antialiasing = m_project.antialiasing;
    m_input.clear();
    m_running = false;
    m_paused = false;
    emit stopped();
}

void GameSession::restart()
{
    const Project p = m_project;
    start(p);
}

GameSession::CommandResult GameSession::runCommand(const QString& code)
{
    if (!m_running || !m_runtime)
        return {false, QStringLiteral("The game isn't running: press Play first"), false};
    log().system("> " + code.trimmed());
    const LuauRuntime::CommandResult r = m_runtime->runCommand(code);
    emit ticked(0);   // repaint now, even while paused
    return {r.ok, r.text, r.waiting};
}

void GameSession::setPaused(bool paused)
{
    if (!m_running || paused == m_paused)
        return;
    m_paused = paused;
    m_lastFrameNs = m_clock.nsecsElapsed();   // don't jump time on resume
    log().system(paused ? "Paused" : "Resumed");
}

void GameSession::onFrame()
{
    const qint64 now = m_clock.nsecsElapsed();
    const double realDt = (now - m_lastFrameNs) / 1e9;
    m_lastFrameNs = now;

    if (realDt > 0)
        m_fps = m_fps * 0.9 + (1.0 / realDt) * 0.1;   // smoothed

    if (m_paused) {
        emit ticked(0);
        return;
    }

    // Clamp so a long hitch (e.g. dragging the window) doesn't teleport things.
    advance(std::min(realDt, 0.1));
}

void GameSession::advance(double dt)
{
    if (!m_running)
        return;
    m_elapsed += dt;
    if (m_runtime)
        m_runtime->update(dt);
    m_physics->step(m_world, dt);
    if (m_runtime) {
        m_runtime->dispatchCollisions(m_physics->takeHits());
        m_runtime->dispatchSensorEvents(m_physics->takeSensorEvents());
        m_runtime->dispatchTouches();
    }
    m_world.destroyFallen();
    m_world.particles.update(dt, m_world.gravity);
    updateCamera(dt);
    emit ticked(dt);
}

void GameSession::updateCamera(double dt)
{
    CameraRig& rig = m_world.cameraRig;
    const double zoom = m_world.zoom;
    const QSizeF view(m_viewportSize.width() / zoom, m_viewportSize.height() / zoom);   // world units

    // Follow: keep the target's centre (plus offset) in the middle of the view.
    if (rig.targetId != 0) {
        if (const Entity* t = m_world.find(rig.targetId)) {
            const QPointF desired = QPointF(t->x + t->w / 2, t->y + t->h / 2) + rig.offset
                                    - QPointF(view.width() / 2, view.height() / 2);
            if (rig.snapNext || rig.smoothing <= 0) {
                m_world.camera = desired;
            } else {
                // Frame-rate independent exponential smoothing.
                const double alpha = 1.0 - std::pow(std::clamp(rig.smoothing, 0.0, 0.999), dt * 60.0);
                m_world.camera += (desired - m_world.camera) * alpha;
            }
            rig.snapNext = false;
        } else {
            rig.targetId = 0;   // target was destroyed
        }
    }

    // Bounds: never show outside the rectangle (centre it if it's smaller than the view).
    if (rig.hasBounds) {
        auto clampAxis = [](double pos, double viewSize, double lo, double size) {
            return size <= viewSize ? lo + (size - viewSize) / 2 : std::clamp(pos, lo, lo + size - viewSize);
        };
        m_world.camera.setX(clampAxis(m_world.camera.x(), view.width(), rig.bounds.x(), rig.bounds.width()));
        m_world.camera.setY(clampAxis(m_world.camera.y(), view.height(), rig.bounds.y(), rig.bounds.height()));
    }

    // Shake: random offset that fades out; only affects drawing, not camera position.
    if (rig.shakeTimeLeft > 0 && dt > 0) {
        rig.shakeTimeLeft = std::max(0.0, rig.shakeTimeLeft - dt);
        const double amp = rig.shakeIntensity * (rig.shakeTimeLeft / std::max(rig.shakeDuration, 1e-6));
        auto rnd = [] { return QRandomGenerator::global()->generateDouble() * 2 - 1; };
        rig.shakeOffset = QPointF(rnd() * amp, rnd() * amp);
    } else if (rig.shakeTimeLeft <= 0) {
        rig.shakeOffset = {};
    }
}

// ------------------------------------------------------------------ windows

GameWindowState* GameSession::window(int id)
{
    auto it = m_windows.find(id);
    return it == m_windows.end() ? nullptr : &it->second;
}

int GameSession::createWindow()
{
    const int id = m_nextWindowId++;
    auto* w = new QWidget(nullptr, Qt::Window);
    w->setAttribute(Qt::WA_QuitOnClose, false);   // closing it never quits the app
    w->setAttribute(Qt::WA_DeleteOnClose, true);
    w->setAutoFillBackground(true);
    w->installEventFilter(this);

    GameWindowState& state = m_windows[id];
    state.widget = w;
    state.owned = true;
    return id;
}

// ------------------------------------------------------------------ widgets

QWidget* GameSession::widgetParent(int windowId)
{
    if (windowId == MainWindowId)
        return m_view;
    GameWindowState* w = window(windowId);
    return w && w->open ? w->widget.data() : nullptr;
}

int GameSession::addWidget(QWidget* widget, int windowId, int kind)
{
    const int id = m_nextWidgetId++;
    m_widgets[id] = {widget, windowId, kind};
    return id;
}

GameWidget* GameSession::widget(int id)
{
    auto it = m_widgets.find(id);
    return it == m_widgets.end() ? nullptr : &it->second;
}

void GameSession::removeWidget(int id)
{
    auto it = m_widgets.find(id);
    if (it == m_widgets.end())
        return;
    if (QWidget* w = it->second.widget) {
        w->blockSignals(true);
        w->deleteLater();
        w->hide();
    }
    m_widgets.erase(it);
}

void GameSession::removeWidgetsOf(int windowId)
{
    std::vector<int> ids;
    for (const auto& [id, gw] : m_widgets)
        if (gw.windowId == windowId)
            ids.push_back(id);
    for (int id : ids)
        removeWidget(id);
}

void GameSession::deleteWidgets()
{
    for (auto& [id, gw] : m_widgets)
        if (QWidget* w = gw.widget) {
            w->blockSignals(true);
            delete w;
        }
    m_widgets.clear();
    m_nextWidgetId = 1;
}

void GameSession::requestQuit()
{
    // Queued: never stop the session from inside the script that asked.
    QMetaObject::invokeMethod(this, [this] {
        if (m_running)
            emit quitRequested();
    }, Qt::QueuedConnection);
}

void GameSession::closeOwnedWindows()
{
    for (auto& [id, state] : m_windows)
        if (state.owned && state.widget) {
            state.widget->removeEventFilter(this);
            delete state.widget;
        }
}

bool GameSession::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::Close || event->type() == QEvent::Resize) {
        for (auto& [id, state] : m_windows) {
            if (state.widget != watched)
                continue;
            if (event->type() == QEvent::Close) {
                state.open = false;
                removeWidgetsOf(id);
                if (m_runtime)
                    m_runtime->windowEvent(id, LuauRuntime::WindowEvent::Close);
            } else if (m_runtime) {
                m_runtime->windowEvent(id, LuauRuntime::WindowEvent::Resize,
                                       static_cast<QResizeEvent*>(event)->size());
            }
            break;
        }
    }
    return QObject::eventFilter(watched, event);
}

} // namespace lumen