#pragma once
// PlayerWindow: the game window of an exported game - just a GameView that
// fills the window. In demo builds it also gets DebugTools (debug keybinds).

#include "core/BuildInfo.h"
#include "core/Project.h"

#include <QWidget>

namespace lumen {

class GameSession;
class GameView;
class DebugTools;

class PlayerWindow : public QWidget
{
    Q_OBJECT
public:
    PlayerWindow(const Project& project, const BuildInfo& build, QWidget* parent = nullptr);

    void startGame();

private:
    Project m_project;
    GameSession* m_session;
    GameView* m_view;
    DebugTools* m_debug = nullptr;
};

} // namespace lumen
