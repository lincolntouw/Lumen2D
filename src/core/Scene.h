#pragma once
// Scene: a list of entities saved as a .scene file (JSON), made in the
// editor's scene view. At runtime, world.loadScene("scenes/level1.scene")
// spawns them, and project.lumen's "scene" is loaded before the main script.
//
// File format (see docs/PROJECT_FORMAT.md):
//   { "lumen": 1, "entities": [ { "name": "Player", "x": 100, "y": 80, ... }, ... ] }
// Missing properties use the Entity defaults from GameWorld.h. An entity's
// children are nested in its "children" array.
//
// In memory the hierarchy is flat: entities is in tree order (each parent
// before its children, siblings in file order), every entity has an id that is
// unique within the scene, and parent is another entity's id (0 = top level).

#include "core/GameWorld.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <vector>

namespace lumen {

struct Scene
{
    std::vector<Entity> entities;   // tree order; ids are scene-local (spawning assigns new ones)

    static bool load(const QString& path, Scene* out, QString* error = nullptr);
    bool save(const QString& path, QString* error = nullptr) const;

    // One entity's own properties (no children).
    static QJsonObject toJson(const Entity& e);
    static Entity fromJson(const QJsonObject& o);

    // A list of entities as nested JSON ("children"), and back. Used for the
    // file and for copy/paste. fromJsonList gives new ids starting at firstId.
    static QJsonArray toJsonList(const std::vector<Entity>& treeOrdered);
    static std::vector<Entity> fromJsonList(const QJsonArray& list, int firstId = 1);

    int nextId() const;              // an id no entity here uses
    int indexOf(int id) const;       // -1 if none
    // Puts entities back in tree order and clears parents that don't exist
    // (or would loop). Call after moving entities around.
    void normalize();
};

} // namespace lumen
