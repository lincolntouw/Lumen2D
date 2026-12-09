#include "core/EntityProperties.h"

#include <QHash>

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
        flag("folder", "Entity", "Folder", &Entity::folder, P::Saved | P::Live),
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

QString EntityProperty::checkNumber(double d) const
{
    if (limit == Positive && !(d > 0))
        return QStringLiteral("%1 must be greater than 0").arg(key);
    if (limit == NonNegative && d < 0)
        return QStringLiteral("%1 must be 0 or more").arg(key);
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
        if (v.isDouble())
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
    }
    return true;
}

} // namespace lumen
