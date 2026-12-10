#include "PlayerWindow.h"

#include "DebugTools.h"

#include "core/GameSession.h"
#include "core/GameView.h"

#include <QIcon>
#include <QVBoxLayout>

namespace lumen {

PlayerWindow::PlayerWindow(const Project& project, const BuildInfo& build, QWidget* parent)
    : QWidget(parent)
    , m_project(project)
    , m_session(new GameSession(this))
    , m_view(new GameView(m_session))
{
    setWindowTitle(build.demo ? project.name + "  [DEMO BUILD]" : project.name);
    resize(project.windowWidth, project.windowHeight);
    if (!project.icon.isEmpty()) {
        const QIcon icon(project.absolute(project.icon));
        if (!icon.isNull())
            setWindowIcon(icon);
    }
    m_session->setHostWindow(this);   // game.window is this window
    connect(m_session, &GameSession::quitRequested, this, &QWidget::close);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_view);

    if (build.demo) {
        m_view->setWatermark("DEMO BUILD  -  F1 for debug keys");
        m_debug = new DebugTools(this, m_session, m_view);
    }
}

void PlayerWindow::startGame()
{
    m_session->start(m_project);
    m_view->setFocus();
}

} // namespace lumen
