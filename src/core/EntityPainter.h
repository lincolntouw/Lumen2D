#pragma once
// EntityPainter: how entities and the editor grid are drawn. Shared by
// GameView (the game) and the editor's scene view, so a scene looks exactly
// like it will in the game.

#include "core/GameWorld.h"

#include <QPainter>
#include <QPixmap>

#include <memory>

class QTextLayout;

namespace lumen {

// The project's "Antialiasing" setting. On: smooth shape edges and text
// (images are smoothed when zoomed out). Off: hard pixel edges everywhere,
// for pixel art. `zoom` is the view's zoom.
void setEntityRenderHints(QPainter& p, bool antialiasing, double zoom);

// Selected characters of a textSelectable entity's text: [start, end).
struct TextSelection
{
    int start = 0, end = 0;
    bool isEmpty() const { return start == end; }
};

// Draws one entity. The painter must already be in world coordinates.
// `image` is the entity's loaded image (null / nullptr = draw the colour);
// circles and polygons clip it to their shape. `projectRoot` resolves font
// files ("assets/pixel.ttf"). `selection` highlights selected text.
void paintEntity(QPainter& p, const Entity& e, const QPixmap* image, const QString& projectRoot,
                 const TextSelection* selection = nullptr);

// Selectable text is laid out with QTextLayout so the mouse can find
// characters: positioned in the entity's frame (centred on the box centre,
// not rotated), exactly as paintEntity draws it. Null if there's no text.
std::unique_ptr<QTextLayout> entityTextLayout(const Entity& e, const QString& projectRoot);
// The character position nearest `local` (entity frame), or -1 without text.
int entityTextCursorAt(const Entity& e, const QString& projectRoot, QPointF local);

// The font an entity's text is drawn with (textSize, not textScaled's fit).
QFont entityFont(const Entity& e, const QString& projectRoot);

// Faint grid + world axes, in screen coordinates.
void paintGrid(QPainter& p, const QSize& size, const QPointF& camera, double zoom, double step = 32);

} // namespace lumen