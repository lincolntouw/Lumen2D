#pragma once
// GameBuilder: exports a project as a standalone Windows game.
//
// Output layout (see docs/BUILDING_GAMES.md):
//   <output>/
//     <Game Name>.exe      <- the player runtime, renamed
//     Qt6*.dll, platforms/ ... (runtime dependencies)
//     game/                <- copy of the project (scripts, assets, project.lumen)
//       build.json         <- { "demo": true/false, ... }
//     .lumen-build         <- marker so a rebuild may safely clear this folder

#include <QString>

#include <functional>

namespace lumen {

struct Project;

struct BuildOptions
{
    QString outputDir;
    bool demo = false;
};

struct BuildResult
{
    bool ok = false;
    bool cancelled = false;
    QString exePath;
    QString error;
};

// Optional hooks while a build runs (called on the building thread).
struct BuildCallbacks
{
    // stage = "Copying game files", done/total = files copied so far / to copy.
    std::function<void(const QString& stage, int done, int total)> progress;
    std::function<bool()> cancelled;   // true = stop as soon as possible
};

class GameBuilder
{
public:
    static QString runtimeDir();                          // <editor exe dir>/runtime
    static QString defaultOutputDir(const Project& project, bool demo);
    static QString exeNameFor(const Project& project);    // "My Game.exe"

    // Synchronous (editor/build/BuildTask runs it on a worker thread). Messages
    // go to the Output panel via LogBus. A cancelled build removes its
    // half-written output folder.
    static BuildResult build(const Project& project, const BuildOptions& options,
                             const BuildCallbacks& callbacks = {});
};

} // namespace lumen
