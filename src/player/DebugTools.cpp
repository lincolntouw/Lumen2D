#include "DebugTools.h"

#include "core/GameSession.h"
#include "core/GameView.h"
#include "core/LogBus.h"
#include "core/widgets/CommandBar.h"
#include "core/widgets/LiveExplorer.h"
#include "core/widgets/OutputView.h"

#include <QMessageBox>
#include <QShortcut>

namespace lumen {

namespace {
const char* kHelp =
    "Demo build debug keys\n\n"
    "F1\tShow this help\n"
    "Ctrl+1\tOutput window\n"
    "Ctrl+2\tLive Explorer\n"
    "Ctrl+3\tFPS / stats overlay + physics outlines\n"
    "Ctrl+4\tCommand Bar (run Luau in the game)\n"
    "Ctrl+P\tPause / resume\n"
    "Ctrl+R\tRestart game";

// Tool windows float above the game window and close with it.
void makeToolWindow(QWidget* w, QWidget* owner)
{
    w->setParent(owner, Qt::Tool);
    w->setAttribute(Qt::WA_QuitOnClose, false);
}
} // namespace

DebugTools::DebugTools(QWidget* window, GameSession* session, GameView* view)
    : QObject(window)
    , m_window(window)
    , m_session(session)
    , m_view(view)
    , m_output(new OutputView)        // created now so it records logs from startup
    , m_explorer(new LiveExplorer(session))
    , m_commandBar(new CommandBar(session))
{
    makeToolWindow(m_output, window);
    m_output->setWindowTitle("Output");
    m_output->resize(560, 300);
    makeToolWindow(m_explorer, window);
    makeToolWindow(m_commandBar, window);
    m_commandBar->resize(620, m_commandBar->sizeHint().height());

    bind("F1", &DebugTools::showHelp);
    bind("Ctrl+1", &DebugTools::toggleOutput);
    bind("Ctrl+2", &DebugTools::toggleLiveExplorer);
    bind("Ctrl+3", &DebugTools::toggleStats);
    bind("Ctrl+4", &DebugTools::toggleCommandBar);
    bind("Ctrl+P", &DebugTools::togglePause);
    bind("Ctrl+R", &DebugTools::restart);

    log().system("Demo build: press F1 for debug keybinds");
}

void DebugTools::bind(const char* keys, void (DebugTools::*slot)())
{
    auto* sc = new QShortcut(QKeySequence(QString::fromLatin1(keys)), m_window);
    sc->setContext(Qt::ApplicationShortcut);   // works even when a tool window has focus
    connect(sc, &QShortcut::activated, this, slot);
}

static void toggleWindow(QWidget* w)
{
    if (w->isVisible()) {
        w->hide();
    } else {
        w->show();
        w->raise();
    }
}

void DebugTools::toggleOutput()       { toggleWindow(m_output); }
void DebugTools::toggleLiveExplorer() { toggleWindow(m_explorer); }
void DebugTools::toggleCommandBar()
{
    toggleWindow(m_commandBar);
    if (m_commandBar->isVisible()) {
        m_commandBar->activateWindow();
        m_commandBar->focusInput();
    }
}

void DebugTools::toggleStats()
{
    const bool on = !m_view->statsVisible();
    m_view->setStatsVisible(on);
    m_view->setPhysicsVisible(on);   // collision boxes, velocities, joints
}
void DebugTools::togglePause()        { m_session->setPaused(!m_session->isPaused()); }

void DebugTools::restart()
{
    log().system("Restarting game");
    m_session->restart();
}

void DebugTools::showHelp()
{
    QMessageBox::information(m_window, "Debug keys", kHelp);
}

} // namespace lumen
