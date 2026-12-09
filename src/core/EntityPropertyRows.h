#pragma once
// EntityPropertyRows: the Properties-panel rows for one or more entities,
// built from the shared property table (core/EntityProperties.cpp). Used by
// Studio's scene editor and by the Live Explorer (Studio and the player), so
// both show the same rows with the same editors: drop-downs for fonts,
// alignment, shape and class, file paths for images, colour pickers.
//
// Folders and sensors aren't checkboxes: an entity's class (core/EntityClass.h)
// is a "Class" drop-down instead.

#include "core/EntityProperties.h"
#include "core/widgets/PropertyRows.h"

#include <functional>

namespace lumen {

struct EntityRowsSource
{
    // What's shown. Several entities: a value is blank where they differ.
    QList<const Entity*> entities;
    // Applies `apply` to every entity, as one edit (one undo step). Returns
    // false, with result.error set, if `apply` refused one (then nothing changes).
    std::function<bool(const std::function<bool(Entity&, PropertyEditResult&)>& apply, PropertyEditResult& result)> edit;
    QString projectRoot;                         // checks image / font paths
    EntityProperty::Where where = EntityProperty::Editor;   // which rows: Editor or Live
    bool liveNumbers = false;                    // round numbers to 2 decimals (they change every frame)
    std::function<QString(const Entity&)> parentName;   // a "Parent" row (one entity), or null
};

QList<PropertyGroup> entityPropertyRows(const EntityRowsSource& source);

// "Default", the project's font files, then the installed font families.
QStringList fontChoices(const QString& projectRoot);

} // namespace lumen
