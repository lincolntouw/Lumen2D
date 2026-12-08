#pragma once
// BuildInfo: the small "build.json" file the editor writes into every exported
// game (next to project.lumen, inside the game/ folder). The player reads it to
// know e.g. whether this is a demo build with debug keybinds enabled.
// See docs/DEMO_BUILDS.md.

#include <QString>

namespace lumen {

struct BuildInfo
{
    static constexpr const char* FileName = "build.json";

    bool demo = false;
    QString engineVersion = LUMEN_VERSION;
    QString builtAt;   // ISO date/time, informational only

    static BuildInfo loadFromFolder(const QString& dir); // missing file => defaults (release)
    bool saveToFolder(const QString& dir, QString* error = nullptr) const;
};

} // namespace lumen
