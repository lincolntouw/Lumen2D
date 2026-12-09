#pragma once
// EntityClass: what kind of thing an entity is, picked when it's created
// (Studio: Add > Box / Folder / Sensor ...) and changed with "Change Class".
// Like Roblox's ClassName: it isn't a checkbox in the Properties panel.
//
// Under the hood a class is just a couple of entity flags (`folder`,
// `sensor`), so scene files and scripts (`world.spawn({ sensor = true })`)
// keep working; scripts can read it as entity.className.

#include <QIcon>
#include <QString>
#include <QStringList>

namespace lumen {

struct Entity;

enum class EntityClass { Entity, Folder, Sensor };

EntityClass classOf(const Entity& e);
QString className(EntityClass c);           // "Entity", "Folder", "Sensor"
QStringList classNames();                   // all of them, in enum order
bool parseClass(const QString& name, EntityClass* out);   // any case
QString classDescription(EntityClass c);    // one line, for menus and tooltips

// Turns `e` into class `c`: sets the flags, and gives a folder-turned-entity
// a size so it can be seen.
void reclass(Entity& e, EntityClass c);

// A new entity of class `c` with that class's defaults (a folder has no size,
// a sensor is a see-through cyan box).
Entity makeEntity(EntityClass c);

// The icon for an entity in trees: folder, sensor, image, text, or its shape
// in its colour.
QIcon entityIcon(const Entity& e);
QIcon classIcon(EntityClass c);

} // namespace lumen
