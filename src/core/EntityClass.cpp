#include "core/EntityClass.h"

#include "core/GameWorld.h"
#include "core/Icons.h"

namespace lumen {

EntityClass classOf(const Entity& e)
{
    if (e.folder) return EntityClass::Folder;
    if (e.sensor) return EntityClass::Sensor;
    return EntityClass::Entity;
}

QString className(EntityClass c)
{
    switch (c) {
    case EntityClass::Folder: return QStringLiteral("Folder");
    case EntityClass::Sensor: return QStringLiteral("Sensor");
    default:                  return QStringLiteral("Entity");
    }
}

QStringList classNames()
{
    return {className(EntityClass::Entity), className(EntityClass::Folder), className(EntityClass::Sensor)};
}

bool parseClass(const QString& name, EntityClass* out)
{
    for (EntityClass c : {EntityClass::Entity, EntityClass::Folder, EntityClass::Sensor})
        if (name.trimmed().compare(className(c), Qt::CaseInsensitive) == 0) {
            *out = c;
            return true;
        }
    return false;
}

QString classDescription(EntityClass c)
{
    switch (c) {
    case EntityClass::Folder: return QStringLiteral("Only holds children: not drawn, no physics");
    case EntityClass::Sensor: return QStringLiteral("Detects what passes through it (onTouch), never blocks anything");
    default:                  return QStringLiteral("A box, image or label; can be solid or a physics body");
    }
}

void reclass(Entity& e, EntityClass c)
{
    e.folder = c == EntityClass::Folder;
    e.sensor = c == EntityClass::Sensor;
    if (c != EntityClass::Folder && (e.w <= 0 || e.h <= 0)) {
        e.w = std::max(e.w, 32.0);
        e.h = std::max(e.h, 32.0);
    }
}

Entity makeEntity(EntityClass c)
{
    Entity e;
    e.name = className(c);
    switch (c) {
    case EntityClass::Folder:
        e.folder = true;
        e.w = e.h = 0;
        break;
    case EntityClass::Sensor:
        e.sensor = true;
        e.w = e.h = 64;
        e.color = QColor(77, 208, 225, 70);   // see-through cyan
        break;
    default:
        e.name = "Box";
        break;
    }
    return e;
}

QIcon classIcon(EntityClass c)
{
    switch (c) {
    case EntityClass::Folder: return icons::folder();
    case EntityClass::Sensor: return icons::get("radio", QColor("#4dd0e1"));
    default:                  return icons::get("square");
    }
}

QIcon entityIcon(const Entity& e)
{
    if (e.folder) return icons::folder();
    if (e.sensor) return classIcon(EntityClass::Sensor);
    if (!e.image.isEmpty()) return icons::get("image");
    const QColor tint = e.color.alpha() ? QColor(e.color.red(), e.color.green(), e.color.blue()) : QColor();
    if (e.shape == EntityShape::Circle) return icons::get("circle", tint);
    if (e.shape == EntityShape::Polygon) return icons::get("triangle", tint);
    if (!e.text.isEmpty()) return icons::get("type");
    return icons::get("square", tint);
}

} // namespace lumen
