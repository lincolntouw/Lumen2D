#pragma once
// InputState: what the player is currently pressing. GameView fills it from Qt
// key/mouse events; scripts read it through the `input` library.

#include <QPointF>
#include <QSet>

namespace lumen {

struct InputState
{
    QSet<int> keysDown;        // Qt::Key values
    QPointF mouseWorld;        // mouse position in world coordinates
    QPointF mouseScreen;       // mouse position in window pixels (for screenSpace entities)
    bool mouseDown = false;    // left button

    void clear() { keysDown.clear(); mouseDown = false; }
};

} // namespace lumen
