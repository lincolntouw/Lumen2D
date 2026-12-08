#pragma once
// EntityPainter: how entities and the editor grid are drawn. Shared by
// GameView (the game) and the editor's scene view, so a scene looks exactly
// like it will in the game.

#include "core/GameWorld.h"

#include <QPainter>
#include <QPixmap>

namespace lumen {

// Draws one entity. The painter must already be in world coordinates.
// `image` is the entity's loaded image (null / nullptr = draw the colour).
// `projectRoot` resolves font files ("assets/pixel.ttf").
void paintEntity(QPainter& p, const Entity& e, const QPixmap* image, const QString& projectRoot);

// The font an entity's text is drawn with (textSize, not textScaled's fit).
QFont entityFont(const Entity& e, const QString& projectRoot);

// Faint grid + world axes, in screen coordinates.
void paintGrid(QPainter& p, const QSize& size, const QPointF& camera, double zoom, double step = 32);

} // namespace lumen