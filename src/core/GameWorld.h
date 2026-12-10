#pragma once
// GameWorld: the plain data of a running game - a list of entities plus the
// camera. It knows nothing about Luau or rendering; LuauRuntime edits it and
// GameView draws it.
//
// To add a new entity property:
//   1. add the field to Entity below,
//   2. add one line for it in core/EntityProperties.cpp: that makes it work
//      in scripts, .scene files, the scene editor and the Live Explorer,
//   3. draw it in EntityPainter.cpp if it's visual,
//   4. document it in docs/SCRIPTING_API.md and editor/resources/api/lumen.d.luau
//      (tests/test_scene.cpp checks that it saves and loads).

#include "core/Particles.h"

#include <QColor>
#include <optional>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <map>
#include <vector>

namespace lumen {

// Where an entity's text sits in its box, per axis: left/top, centre, right/bottom.
// Values match Enum.XAlignment / Enum.YAlignment in scripts (api/Enum.cpp).
enum class TextAlign { Start = 0, Center = 1, End = 2 };

// The entity's outline, for drawing, overlaps and physics. Values match
// Enum.Shape in scripts. The box (x, y, w, h) is always the bounding box.
enum class EntityShape { Box = 0, Circle = 1, Polygon = 2 };

// A spritesheet animation playing on an entity (entity:playAnimation). Runtime
// only: never saved. GameWorld::animate moves it on every frame.
struct SpriteAnimation
{
    QList<int> frames;       // frame numbers (1 = the sheet's top-left cell), in order
    double fps = 10;
    bool loop = true;
    bool playing = false;
    double time = 0;         // seconds since it started
};

// Horizontal names: "left", "center", "right"; vertical: "top", "center", "bottom".
QString textAlignName(TextAlign a, bool horizontal);
// Parses those names ("centre" and "middle" work too). False if `name` isn't one.
bool parseTextAlign(const QString& name, bool horizontal, TextAlign* out);
QString textAlignChoices(bool horizontal);   // "left, center or right", for error messages

struct Entity
{
    int id = 0;
    QString name = "Entity";
    double x = 0, y = 0;          // top-left corner, world units (pixels at zoom 1)
    double w = 32, h = 32;
    double rotation = 0;          // degrees, clockwise, around the centre
    QColor color = QColor("#4fc3f7");
    QString image;                // optional, path relative to the project folder
    // Spritesheets: the image is a grid of sheetColumns x sheetRows frames
    // (cells), numbered 1, 2, ... left to right, then top to bottom; only
    // `frame` is drawn. 1 x 1 = the whole image.
    int sheetColumns = 1, sheetRows = 1;
    int frame = 1;
    bool flipX = false, flipY = false;   // mirror the image (a character facing left)
    SpriteAnimation animation;           // entity:playAnimation
    // Set by the engine: physics steps at a fixed 60 Hz, so at higher frame
    // rates a body is drawn between its last two steps: at x/y/rotation plus
    // these. Only for drawing (GameView) and the camera; 0 for everything else.
    QPointF drawOffset;
    double drawRotationOffset = 0;
    QString text;                 // optional label drawn in the box
    bool visible = true;
    bool screenSpace = false;     // fixed to the screen: x/y are window pixels; camera, zoom and shake don't move it (HUD)

    // How the text looks (core/EntityPainter.cpp draws it).
    QString font;                 // "" = default; a font family ("Arial") or a font file in the project ("assets/pixel.ttf")
    double textSize = 14;         // pixels (world units, so it zooms with the camera)
    QColor textColor = Qt::white;
    bool bold = false, italic = false, underline = false;
    bool textScaled = false;      // grow / shrink the text to fill the box (ignores textSize)
    bool textWrap = true;         // break long lines at the box's width
    TextAlign textXAlign = TextAlign::Center;
    TextAlign textYAlign = TextAlign::Center;
    int z = 0;                    // draw order: higher draws on top
    bool textSelectable = false;  // the player can select the text with the mouse and copy it (Ctrl+C)

    // Shape. Circle: diameter = the box's smaller side, centred. Polygon: up
    // to 8 corners as fractions of the box (0,0 = top-left, 1,1 = bottom-right),
    // made convex (its convex hull).
    EntityShape shape = EntityShape::Box;
    QList<QPointF> points;
    QStringList tags;             // "enemy", "coin": world.findTagged / entity:hasTag

    // Physics (core/PhysicsWorld.cpp runs these on Box2D). Collision shapes
    // are the entity's (rotated) box.
    bool solid = false;           // physics bodies can't move through it
    bool physics = false;         // moved by the engine: velocity, gravity, solids
    bool anchored = false;        // not moved by gravity or pushes, only by its own velocity
    double vx = 0, vy = 0;        // velocity in pixels per second (physics/anchored bodies)
    double gravityScale = 1;      // multiplies world gravity for this body
    double mass = 1;              // heavier bodies push lighter ones further
    double friction = 1;          // 0 = ice, 1 = normal, 2 = sticky
    double bounciness = 0;        // 0 = thud, 1 = bounces back to the same height
    double angularVelocity = 0;   // degrees per second, clockwise
    bool lockRotation = false;    // physics never rotates it (players)
    bool oneWay = false;          // solid only from above (its top side): jump up through, land on it
    double drag = 0;              // slows a moving body down by itself (top-down games: friction with the floor)
    // Hitbox: the part of the box that collides (physics, onTouch, overlaps,
    // raycasts, entity:move), as fractions of the box: 0,0 = top-left, 1,1 =
    // bottom-right. Default: all of it. A tree's trunk: 0.4, 0.85, 0.2, 0.15.
    double hitboxX = 0, hitboxY = 0, hitboxW = 1, hitboxH = 1;
    bool sensor = false;          // never blocks or pushes anything, but still detects (onTouch, world.query)
    // Found by world.query, entity:overlapping, onTouch and raycasts. Turn it
    // off for things that are only there to look at (ground tiles, decoration):
    // queries skip them, and get faster with thousands of them around.
    bool canQuery = true;
    bool onGround = false;        // set by the engine: standing on something solid

    // Hierarchy. Positions are always world positions: a parent doesn't move
    // its children at runtime (in the scene editor they move together).
    // Destroying an entity destroys its children too.
    int parent = 0;               // id of the parent entity, 0 = none
    bool folder = false;          // only groups children: not drawn, no physics, never hit
};

// Optional camera behaviour driven by the `camera` script library.
// GameSession::updateCamera() applies it once per frame, after scripts run.
struct CameraRig
{
    int targetId = 0;          // entity to follow; 0 = not following
    double smoothing = 0;      // 0 = locked to the target, 0.9 = very smooth
    QPointF offset;            // added to the target's centre
    bool snapNext = false;     // jump straight to the target on the next update
    bool hasBounds = false;    // keep the view inside `bounds`
    QRectF bounds;
    double shakeIntensity = 0; // pixels
    double shakeDuration = 0;  // seconds (total)
    double shakeTimeLeft = 0;
    QPointF shakeOffset;       // current random offset, added only when drawing
};

class GameWorld
{
public:
    Entity& spawn();
    Entity* find(int id);
    Entity* findByName(const QString& name);
    bool destroy(int id);                                 // and its descendants
    int destroyFallen();                                  // bodies below fallenHeight; returns how many
    void animate(double dt);                              // moves playing spritesheet animations on
    std::vector<const Entity*> children(int id) const;    // spawn order
    bool isAncestor(int ancestor, int id) const;          // is ncestor above id?
    // Re-parents id under parent (0 = none). False if that would make a loop.
    bool setParent(int id, int parent);
    void clear();

    const std::map<int, Entity>& entities() const { return m_entities; }
    std::vector<const Entity*> drawOrder() const;   // sorted by z, then (ySort) bottom edge, then spawn order

    QColor background = QColor("#1e1e24");
    bool antialiasing = true;   // project setting / game.window.antialiasing (EntityPainter: setEntityRenderHints)
    // Y-sort (2.5D / top-down): entities with the same z are drawn by their
    // bottom edge, lower ones in front, so you can walk behind a tree.
    bool ySort = false;
    QPointF camera;          // world position shown at the top-left of the view
    double zoom = 1.0;
    CameraRig cameraRig;
    QPointF gravity;         // pixels/s^2 applied to physics bodies, e.g. (0, 900)
    ParticleSystem particles;   // world.burst (core/Particles.h)
    // Physics / anchored bodies whose top goes below this y are destroyed
    // (project "Destroy fallen entities", world.setFallenHeight). Off if unset.
    std::optional<double> fallenHeight;

private:
    std::map<int, Entity> m_entities;   // map keeps references stable
    int m_nextId = 1;
};

} // namespace lumen
