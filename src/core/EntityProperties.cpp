#include "core/EntityProperties.h"

#include <QHash>
#include <QJsonArray>
#include <QRegularExpression>

namespace lumen {

namespace {

using P = EntityProperty;

P num(const char* key, const char* group, const char* label, double Entity::*f, P::Limit limit = P::Any, unsigned where = P::All)
{
    P p{key, group, label, P::Number, limit, where};
    p.number = f;
    return p;
}

P flag(const char* key, const char* group, const char* label, bool Entity::*f, unsigned where = P::All)
{
    P p{key, group, label, P::Bool, P::Any, where};
    p.flag = f;
    return p;
}

P integer(const char* key, const char* group, const char* label, int Entity::*f)
{
    P p{key, group, label, P::Integer, P::Positive};   // all whole-number properties but z are 1 or more
    p.integer = f;
    return p;
}

P text(const char* key, const char* group, const char* label, QString Entity::*f, P::Limit limit = P::Any)
{
    P p{key, group, label, P::Text, limit};
    p.text = f;
    return p;
}

P color(const char* key, const char* group, const char* label, QColor Entity::*f)
{
    P p{key, group, label, P::Color};
    p.color = f;
    return p;
}

P align(const char* key, const char* label, TextAlign Entity::*f, bool horizontal)
{
    P p{key, "Text", label, horizontal ? P::XAlign : P::YAlign};
    p.align = f;
    return p;
}

P shapeProp()
{
    P p{"shape", "Physics", "Shape", P::Shape};
    p.shape = &Entity::shape;
    return p;
}

P tagsProp()
{
    P p{"tags", "Entity", "Tags", P::Tags};
    p.tags = &Entity::tags;
    return p;
}

P pointsProp()
{
    P p{"points", "Physics", "Polygon points", P::Points};
    p.points = &Entity::points;
    return p;
}

P always(P p)
{
    p.alwaysSaved = true;
    return p;
}

constexpr unsigned Runtime = P::Live;   // runtime state: scenes always start without it

std::vector<P> makeTable()
{
    P z{"z", "Entity", "Z (draw order)", P::Integer};
    z.integer = &Entity::z;
    // Order = the order of the editors' rows (grouped by `group`).
    return {
        always(text("name", "Entity", "Name", &Entity::name, P::NotEmpty)),
        tagsProp(),
        flag("folder", "Entity", "Folder", &Entity::folder, P::Saved),   // a class: see EntityClass.h
        flag("visible", "Entity", "Visible", &Entity::visible),
        flag("screenSpace", "Entity", "Screen space (HUD)", &Entity::screenSpace),
        z,

        always(num("x", "Transform", "X", &Entity::x)),
        always(num("y", "Transform", "Y", &Entity::y)),
        num("w", "Transform", "Width", &Entity::w, P::NonNegative),
        num("h", "Transform", "Height", &Entity::h, P::NonNegative),
        num("rotation", "Transform", "Rotation", &Entity::rotation),

        color("color", "Appearance", "Color", &Entity::color),
        text("image", "Appearance", "Image", &Entity::image),
        integer("sheetColumns", "Appearance", "Sheet columns", &Entity::sheetColumns),
        integer("sheetRows", "Appearance", "Sheet rows", &Entity::sheetRows),
        integer("frame", "Appearance", "Frame", &Entity::frame),
        flag("flipX", "Appearance", "Flip X", &Entity::flipX),
        flag("flipY", "Appearance", "Flip Y", &Entity::flipY),

        text("text", "Text", "Text", &Entity::text),
        text("font", "Text", "Font", &Entity::font),
        num("textSize", "Text", "Size", &Entity::textSize, P::Positive),
        flag("textScaled", "Text", "Scaled (fit box)", &Entity::textScaled),
        color("textColor", "Text", "Color", &Entity::textColor),
        flag("bold", "Text", "Bold", &Entity::bold),
        flag("italic", "Text", "Italic", &Entity::italic),
        flag("underline", "Text", "Underline", &Entity::underline),
        flag("textWrap", "Text", "Wrap", &Entity::textWrap),
        align("textXAlign", "Align", &Entity::textXAlign, true),
        align("textYAlign", "Vertical align", &Entity::textYAlign, false),
        flag("textSelectable", "Text", "Selectable", &Entity::textSelectable),

        flag("solid", "Physics", "Solid", &Entity::solid),
        flag("physics", "Physics", "Physics body", &Entity::physics),
        flag("anchored", "Physics", "Anchored", &Entity::anchored),
        num("vx", "Physics", "Velocity X", &Entity::vx, P::Any, Runtime),
        num("vy", "Physics", "Velocity Y", &Entity::vy, P::Any, Runtime),
        num("angularVelocity", "Physics", "Spin", &Entity::angularVelocity, P::Any, Runtime),
        num("mass", "Physics", "Mass", &Entity::mass, P::Positive),
        num("gravityScale", "Physics", "Gravity scale", &Entity::gravityScale),
        num("friction", "Physics", "Friction", &Entity::friction, P::NonNegative),
        num("bounciness", "Physics", "Bounciness", &Entity::bounciness, P::NonNegative),
        flag("lockRotation", "Physics", "Lock rotation", &Entity::lockRotation),
        shapeProp(),
        pointsProp(),
        flag("oneWay", "Physics", "One-way (solid from above)", &Entity::oneWay),
        num("drag", "Physics", "Drag", &Entity::drag, P::NonNegative),
        num("hitboxX", "Hitbox", "X (0..1 of the box)", &Entity::hitboxX),
        num("hitboxY", "Hitbox", "Y (0..1 of the box)", &Entity::hitboxY),
        num("hitboxW", "Hitbox", "Width (0..1)", &Entity::hitboxW, P::NonNegative),
        num("hitboxH", "Hitbox", "Height (0..1)", &Entity::hitboxH, P::NonNegative),
        flag("sensor", "Physics", "Sensor", &Entity::sensor, P::Saved),   // a class: see EntityClass.h
        flag("canQuery", "Physics", "Can query (found by queries)", &Entity::canQuery),
    };
}

QString numberText(double v) { return QString::number(v, 'g', 10); }

} // namespace

const std::vector<EntityProperty>& entityProperties()
{
    static const std::vector<EntityProperty> table = makeTable();
    return table;
}

const EntityProperty* findEntityProperty(const QString& key)
{
    static const QHash<QString, const EntityProperty*> byKey = [] {
        QHash<QString, const EntityProperty*> h;
        for (const EntityProperty& p : entityProperties())
            h.insert(QString::fromLatin1(p.key), &p);
        return h;
    }();
    return byKey.value(key, nullptr);
}

const EntityProperty* findEntityProperty(const char* key)
{
    return findEntityProperty(QString::fromUtf8(key));
}

QString colorToText(const QColor& c)
{
    return c.alpha() == 255 ? c.name() : c.name(QColor::HexArgb);
}

QString alignChoiceName(TextAlign a, bool horizontal)
{
    static const QStringList x{"Left", "Center", "Right"}, y{"Top", "Center", "Bottom"};
    return (horizontal ? x : y).value(int(a));
}

QString shapeName(EntityShape s)
{
    switch (s) {
    case EntityShape::Circle:  return QStringLiteral("Circle");
    case EntityShape::Polygon: return QStringLiteral("Polygon");
    default:                   return QStringLiteral("Box");
    }
}

bool parseShape(const QString& name, EntityShape* out)
{
    const QString n = name.trimmed().toLower();
    if (n == "box" || n == "rectangle") { *out = EntityShape::Box; return true; }
    if (n == "circle")                  { *out = EntityShape::Circle; return true; }
    if (n == "polygon")                 { *out = EntityShape::Polygon; return true; }
    return false;
}

QString pointsToText(const QList<QPointF>& points)
{
    QStringList parts;
    for (const QPointF& p : points)
        parts << QStringLiteral("%1,%2").arg(QString::number(p.x(), 'g', 6), QString::number(p.y(), 'g', 6));
    return parts.join("  ");
}

namespace {
QString checkPointList(const QList<QPointF>& pts)
{
    if (pts.size() < 3 || pts.size() > MaxPolygonPoints)
        return QStringLiteral("A polygon needs 3 to %1 points (it has %2)").arg(MaxPolygonPoints).arg(pts.size());
    for (const QPointF& p : pts)
        if (p.x() < 0 || p.x() > 1 || p.y() < 0 || p.y() > 1)
            return QStringLiteral("Polygon points are fractions of the box: 0 to 1 (got %1, %2)").arg(p.x()).arg(p.y());
    return {};
}
} // namespace

QString parsePoints(const QString& text, QList<QPointF>* out)
{
    QList<QPointF> pts;
    const QString t = text.trimmed();
    if (t.isEmpty()) {
        out->clear();   // no points: a polygon falls back to its box
        return {};
    }
    // Any separators work ("0.5,0 1,1 0,1", "(0.5, 0) (1, 1) (0, 1)"): the
    // numbers are read in order and paired up.
    static const QRegularExpression number(R"(-?(\d+\.?\d*|\.\d+))");
    static const QRegularExpression allowed(R"(^[\d.\-\s,;()]*$)");
    if (!allowed.match(t).hasMatch())
        return "Points look like \"0.5,0  1,1  0,1\" (x,y pairs, 0 to 1)";
    QList<double> values;
    for (auto it = number.globalMatch(t); it.hasNext();)
        values << it.next().captured(0).toDouble();
    if (values.size() % 2)
        return "Points come in x,y pairs (there's an odd number of values)";
    for (int i = 0; i + 1 < values.size(); i += 2)
        pts << QPointF(values[i], values[i + 1]);
    if (const QString err = checkPointList(pts); !err.isEmpty())
        return err;
    *out = pts;
    return {};
}

QString EntityProperty::checkNumber(double d) const
{
    if (limit == Positive && !(d > 0))
        return QStringLiteral("%1 must be greater than 0").arg(key);
    if (limit == NonNegative && d < 0)
        return QStringLiteral("%1 must be 0 or more").arg(key);
    return {};
}

QString checkTag(const QString& tag)
{
    if (tag.trimmed().isEmpty())
        return QStringLiteral("A tag can't be empty");
    if (tag.contains(','))
        return QStringLiteral("A tag can't contain a comma: %1").arg(tag);
    return {};
}

QString tagsToText(const QStringList& tags) { return tags.join(", "); }

QString parseTags(const QString& text, QStringList* out)
{
    QStringList list;
    for (const QString& part : text.split(',', Qt::SkipEmptyParts)) {
        const QString t = part.trimmed();
        if (!t.isEmpty() && !list.contains(t))
            list << t;
    }
    *out = list;
    return {};
}

QString EntityProperty::toText(const Entity& e) const
{
    switch (type) {
    case Text:    return e.*text;
    case Number:  return numberText(e.*number);
    case Integer: return QString::number(e.*integer);
    case Bool:    return e.*flag ? QStringLiteral("true") : QStringLiteral("false");
    case Color:   return colorToText(e.*color);
    case XAlign:  return alignChoiceName(e.*align, true);
    case YAlign:  return alignChoiceName(e.*align, false);
    case Shape:   return shapeName(e.*shape);
    case Points:  return pointsToText(e.*points);
    case Tags:    return tagsToText(e.*tags);
    }
    return {};
}

QString EntityProperty::fromText(Entity& e, const QString& value) const
{
    const QString v = value.trimmed();
    switch (type) {
    case Text:
        if (limit == NotEmpty && v.isEmpty())
            return QStringLiteral("The %1 can't be empty").arg(key);
        // Free text keeps its spaces; names and paths don't.
        e.*text = (text == &Entity::text) ? value : v;
        return {};
    case Number: {
        bool ok = false;
        const double d = v.toDouble(&ok);
        if (!ok)
            return "Not a number: " + value;
        if (const QString err = checkNumber(d); !err.isEmpty())
            return err;
        e.*number = d;
        return {};
    }
    case Integer: {
        bool ok = false;
        const int i = v.toInt(&ok);
        if (!ok)
            return "Not a whole number: " + value;
        if (const QString err = checkNumber(i); !err.isEmpty())
            return err;
        e.*integer = i;
        return {};
    }
    case Bool:
        if (v != "true" && v != "false")
            return "Must be true or false";
        e.*flag = v == "true";
        return {};
    case Color: {
        const QColor c(v);
        if (!c.isValid())
            return "Not a colour: " + value;
        e.*color = c;
        return {};
    }
    case XAlign:
    case YAlign:
        if (!parseTextAlign(v, type == XAlign, &(e.*align)))
            return "Pick " + textAlignChoices(type == XAlign);
        return {};
    case Shape:
        if (!parseShape(v, &(e.*shape)))
            return "Pick Box, Circle or Polygon";
        return {};
    case Points:
        return parsePoints(v, &(e.*points));
    case Tags:
        return parseTags(v, &(e.*tags));
    }
    return {};
}

QJsonValue EntityProperty::toJson(const Entity& e) const
{
    switch (type) {
    case Text:    return e.*text;
    case Number:  return e.*number;
    case Integer: return e.*integer;
    case Bool:    return e.*flag;
    case Color:   return colorToText(e.*color);
    case XAlign:  return textAlignName(e.*align, true);    // files store "left"
    case YAlign:  return textAlignName(e.*align, false);
    case Shape:   return shapeName(e.*shape).toLower();   // files store "circle"
    case Points: {
        QJsonArray list;
        for (const QPointF& p : e.*points)
            list.append(QJsonArray{p.x(), p.y()});
        return list;
    }
    case Tags:
        return QJsonArray::fromStringList(e.*tags);
    }
    return {};
}

void EntityProperty::fromJson(Entity& e, const QJsonValue& v) const
{
    if (v.isUndefined() || v.isNull())
        return;
    switch (type) {
    case Text:
        if (v.isString() && !(limit == NotEmpty && v.toString().trimmed().isEmpty()))
            e.*text = v.toString();
        break;
    case Number:
        if (v.isDouble() && checkNumber(clampNumber(v.toDouble())).isEmpty())
            e.*number = clampNumber(v.toDouble());
        break;
    case Integer:
        if (v.isDouble() && checkNumber(v.toInt(e.*integer)).isEmpty())
            e.*integer = v.toInt(e.*integer);
        break;
    case Bool:
        if (v.isBool())
            e.*flag = v.toBool();
        break;
    case Color:
        if (const QColor c(v.toString()); c.isValid())
            e.*color = c;
        break;
    case XAlign:
    case YAlign:
        parseTextAlign(v.toString(), type == XAlign, &(e.*align));
        break;
    case Shape:
        parseShape(v.toString(), &(e.*shape));
        break;
    case Points: {
        QList<QPointF> pts;
        for (const QJsonValue& p : v.toArray()) {
            const QJsonArray xy = p.toArray();
            if (xy.size() == 2)
                pts << QPointF(xy[0].toDouble(), xy[1].toDouble());
        }
        if (checkPointList(pts).isEmpty())
            e.*points = pts;
        break;
    }
    case Tags: {
        QStringList list;
        for (const QJsonValue& t : v.toArray())
            if (t.isString() && checkTag(t.toString()).isEmpty() && !list.contains(t.toString().trimmed()))
                list << t.toString().trimmed();
        e.*tags = list;
        break;
    }
    }
}

bool EntityProperty::isDefault(const Entity& e) const
{
    static const Entity d;
    switch (type) {
    case Text:    return e.*text == d.*text;
    case Number:  return e.*number == d.*number;
    case Integer: return e.*integer == d.*integer;
    case Bool:    return e.*flag == d.*flag;
    case Color:   return e.*color == d.*color;
    case XAlign:
    case YAlign:  return e.*align == d.*align;
    case Shape:   return e.*shape == d.*shape;
    case Points:  return (e.*points).isEmpty();
    case Tags:    return (e.*tags).isEmpty();
    }
    return true;
}

} // namespace lumen
