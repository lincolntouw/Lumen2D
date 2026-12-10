#pragma once
// InputState: what the player is pressing. GameView fills it from Qt key and
// mouse events (pressKey, pressMouse, ...); scripts read it through the
// `input` library, and its events become the input.keyPressed / mousePressed
// / ... signals at the start of the next frame (LuauRuntime::dispatchInput).

#include <QPointF>
#include <QSet>

#include <utility>
#include <vector>

namespace lumen {

struct InputEvent
{
    enum Kind { KeyDown, KeyUp, MouseDown, MouseUp, MouseMove, Wheel };
    Kind kind = KeyDown;
    int key = 0;              // Qt::Key (KeyDown / KeyUp)
    int button = 0;           // Qt::MouseButton (MouseDown / MouseUp)
    QPointF world, screen;    // the mouse position then
    double delta = 0;         // Wheel: notches, + = away from you (up)
};

struct InputState
{
    QSet<int> keysDown;        // Qt::Key values
    QPointF mouseWorld;        // mouse position in world coordinates
    QPointF mouseScreen;       // mouse position in window pixels (for screenSpace entities)
    bool mouseDown = false;    // left button
    QSet<int> buttonsDown;     // Qt::MouseButton values

    // Since the start of this frame (cleared by endFrame).
    QSet<int> keysPressed, keysReleased;
    QSet<int> buttonsPressed, buttonsReleased;
    double wheel = 0;

    // --- GameView calls these ---
    void pressKey(int key)
    {
        if (keysDown.contains(key))
            return;
        keysDown.insert(key);
        keysPressed.insert(key);
        push(InputEvent::KeyDown, key, 0);
    }
    void releaseKey(int key)
    {
        if (!keysDown.remove(key))
            return;
        keysReleased.insert(key);
        push(InputEvent::KeyUp, key, 0);
    }
    void pressMouse(int button)
    {
        if (button == 1)   // Qt::LeftButton
            mouseDown = true;
        if (buttonsDown.contains(button))
            return;
        buttonsDown.insert(button);
        buttonsPressed.insert(button);
        push(InputEvent::MouseDown, 0, button);
    }
    void releaseMouse(int button)
    {
        if (button == 1)
            mouseDown = false;
        if (!buttonsDown.remove(button))
            return;
        buttonsReleased.insert(button);
        push(InputEvent::MouseUp, 0, button);
    }
    void moveMouse(QPointF world, QPointF screen)
    {
        mouseWorld = world;
        mouseScreen = screen;
        // One move event per frame is plenty: update the last one.
        if (!events.empty() && events.back().kind == InputEvent::MouseMove) {
            events.back().world = world;
            events.back().screen = screen;
            return;
        }
        push(InputEvent::MouseMove, 0, 0);
    }
    void scroll(double notches)
    {
        wheel += notches;
        push(InputEvent::Wheel, 0, 0, notches);
    }
    // Focus left the game: let go of everything (fires the release events).
    void clear()
    {
        for (int key : QSet<int>(keysDown))
            releaseKey(key);
        for (int button : QSet<int>(buttonsDown))
            releaseMouse(button);
        keysDown.clear();
        mouseDown = false;
    }

    // --- GameSession calls these ---
    std::vector<InputEvent> takeEvents() { return std::exchange(events, {}); }
    void endFrame()
    {
        keysPressed.clear();
        keysReleased.clear();
        buttonsPressed.clear();
        buttonsReleased.clear();
        wheel = 0;
    }

    std::vector<InputEvent> events;   // not dispatched yet

private:
    void push(InputEvent::Kind kind, int key, int button, double delta = 0)
    {
        if (events.size() >= 1000)
            return;   // nothing is reading them (no game running)
        InputEvent e;
        e.kind = kind;
        e.key = key;
        e.button = button;
        e.world = mouseWorld;
        e.screen = mouseScreen;
        e.delta = delta;
        events.push_back(e);
    }
};

} // namespace lumen
