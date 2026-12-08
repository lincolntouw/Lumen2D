#include "ViewportPanel.h"

#include "core/GameSession.h"
#include "core/GameView.h"

#include <QVBoxLayout>

namespace lumen {

ViewportPanel::ViewportPanel(QWidget* parent)
    : QWidget(parent)
    , m_session(new GameSession(this))
    , m_view(new GameView(m_session))
{
    m_view->setEditorMode(true);
    m_view->setIdleText("Press F5 to Play\n\nRight-drag to pan  •  Mouse wheel to zoom");

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_view);

    connect(m_session, &GameSession::started, this, [this] { emit playStateChanged(true); });
    connect(m_session, &GameSession::stopped, this, [this] { emit playStateChanged(false); });
    connect(m_session, &GameSession::quitRequested, this, &ViewportPanel::stop);   // game.window:close()
}

void ViewportPanel::play(const Project& project)
{
    m_session->start(project);
    m_view->setFocus();
}

void ViewportPanel::stop()
{
    m_session->stop();
}

bool ViewportPanel::isPlaying() const
{
    return m_session->isRunning();
}

void ViewportPanel::setProjectBackground(const QColor& color)
{
    if (!m_session->isRunning()) {
        m_session->world().background = color;
        m_view->update();
    }
}

} // namespace lumen
