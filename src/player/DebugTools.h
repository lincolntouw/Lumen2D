#pragma once
// DebugTools: keybinds that only exist in DEMO builds.
//
//   F1      show this list
//   Ctrl+1  Output window (print/warn/errors)
//   Ctrl+2  Live Explorer (entities + live properties)
//   Ctrl+3  FPS / stats overlay
//   Ctrl+P  pause / resume
//   Ctrl+R  restart the game
//
// To add a keybind: add a line in DebugTools::DebugTools() and to kHelp in
// DebugTools.cpp, then document it in docs/DEMO_BUILDS.md.

#include <QObject>

class QWidget;

namespace lumen {

class GameSession;
class GameView;
class OutputView;
class LiveExplorer;

class DebugTools : public QObject
{
    Q_OBJECT
public:
    DebugTools(QWidget* window, GameSession* session, GameView* view);

private:
    void bind(const char* keys, void (DebugTools::*slot)());
    void toggleOutput();
    void toggleLiveExplorer();
    void toggleStats();
    void togglePause();
    void restart();
    void showHelp();

    QWidget* m_window;
    GameSession* m_session;
    GameView* m_view;
    OutputView* m_output;
    LiveExplorer* m_explorer;
};

} // namespace lumen
