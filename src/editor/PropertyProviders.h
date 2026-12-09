#pragma once
// PropertyProviders: decides WHAT the Properties panel shows for a file or
// folder, and how editable rows write their new value back.
//
// Every file gets the generic "File"/"Folder" group. Extra groups come from
// providers registered per file extension in PropertyProviders.cpp - that's
// where to add richer (and editable) properties for your own file types later
// (e.g. ".scene", ".anim").

#include "core/widgets/PropertyRows.h"

namespace lumen {

struct Project;

// `project` may be null (no project open).
QList<PropertyGroup> propertiesFor(const QString& path, const Project* project);

} // namespace lumen
