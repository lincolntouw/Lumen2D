#pragma once
// EntityProperties: one table that describes every plain Entity property
// (name, type, group, limits, where it shows up). Everything that reads or
// writes entity properties by name uses it:
//   Scene.cpp           saving / loading .scene files
//   api/Entity.cpp      entity.x / entity.x = 5 in scripts, world.spawn{...}
//   LiveExplorer        the running game's property list
//   SceneDocument       the scene editor's Properties panel
// so a new property is one line in EntityProperties.cpp (plus drawing it, if
// it's visual, and documenting it).
//
// Properties that need the world (parent) or are computed (id, alive,
// onGround) aren't in the table; each user handles those itself.

#include "core/GameWorld.h"

#include <QJsonValue>
#include <QString>
#include <vector>

namespace lumen {

struct EntityProperty
{
    enum Type { Text, Number, Integer, Bool, Color, XAlign, YAlign, Shape, Points, Tags };
    enum Limit {
        Any,
        NonNegative,   // 0 or more (scripts and files clamp, editors refuse)
        Positive,      // more than 0 (refused everywhere; files keep the default)
        NotEmpty,      // text that can't be blank (trimmed)
    };
    enum Where : unsigned {
        Saved = 1,     // in .scene files
        Editor = 2,    // in the scene editor's Properties panel
        Live = 4,      // in the Live Explorer
        All = Saved | Editor | Live,
    };

    const char* key;       // script / file name: "textSize"
    const char* group;     // "Text"
    const char* label;     // scene editor name: "Size"
    Type type;
    Limit limit = Any;
    unsigned where = All;
    bool alwaysSaved = false;   // written even when it's the default (name, x, y)

    // Exactly one of these is set, matching `type`.
    double Entity::*number = nullptr;     // Number
    int Entity::*integer = nullptr;       // Integer
    bool Entity::*flag = nullptr;         // Bool
    QString Entity::*text = nullptr;      // Text
    QColor Entity::*color = nullptr;      // Color
    TextAlign Entity::*align = nullptr;   // XAlign / YAlign
    EntityShape Entity::*shape = nullptr; // Shape
    QList<QPointF> Entity::*points = nullptr;   // Points
    QStringList Entity::*tags = nullptr;        // Tags

    bool in(Where w) const { return where & w; }

    // As text for an editor: numbers like "12.5", colours "#rrggbb" (or
    // "#aarrggbb"), bools "true"/"false", alignments "Left"/"Top"...
    QString toText(const Entity& e) const;
    // Parses editor text into `e`. Returns an error message (and leaves `e`
    // alone) if the text isn't valid.
    QString fromText(Entity& e, const QString& value) const;

    QJsonValue toJson(const Entity& e) const;
    void fromJson(Entity& e, const QJsonValue& v) const;   // invalid: keeps the current value
    bool isDefault(const Entity& e) const;

    // Error for a number outside the limit, or "" if it's fine.
    QString checkNumber(double d) const;
    double clampNumber(double d) const { return limit == NonNegative && d < 0 ? 0 : d; }
};

const std::vector<EntityProperty>& entityProperties();
const EntityProperty* findEntityProperty(const QString& key);
const EntityProperty* findEntityProperty(const char* key);

QString colorToText(const QColor& c);   // "#rrggbb", or "#aarrggbb" if not opaque
QString alignChoiceName(TextAlign a, bool horizontal);   // "Left" / "Top" ... (like the script enums)
QString shapeName(EntityShape s);                          // "Box" / "Circle" / "Polygon"
bool parseShape(const QString& name, EntityShape* out);    // case-insensitive
// Polygon points as editor text, "0.5,0  1,1  0,1", and back. parsePoints
// returns an error message ("" if fine); 3 to 8 points, each 0..1.
QString pointsToText(const QList<QPointF>& points);
QString parsePoints(const QString& text, QList<QPointF>* out);
constexpr int MaxPolygonPoints = 8;   // Box2D's limit

// Tags as editor text, "enemy, flying", and back (trimmed, no repeats).
// A tag can't be empty or contain a comma. parseTags returns an error or "".
QString tagsToText(const QStringList& tags);
QString parseTags(const QString& text, QStringList* out);
QString checkTag(const QString& tag);   // error, or "" if it's a fine tag

} // namespace lumen
