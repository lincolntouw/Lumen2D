#pragma once
// Project: the contents of a project's "project.lumen" file (JSON).
// The format is documented in docs/PROJECT_FORMAT.md - keep them in sync.

#include <QColor>
#include <QString>

namespace lumen {

struct Project
{
    static constexpr const char* FileName = "project.lumen";
    static constexpr int FormatVersion = 1;

    QString name = "Untitled Game";
    QString rootDir;                         // absolute folder that contains project.lumen
    QString mainScript = "scripts/main.luau"; // relative to rootDir
    QString startScene;                      // optional .scene loaded before the main script
    QString icon;                            // optional image used as the built exe's and the window's icon
    int windowWidth = 960;
    int windowHeight = 540;
    QColor background = QColor("#1e1e24");
    bool antialiasing = true;                // smooth edges and text; off = crisp pixels (pixel art)
    // Clean-up: physics bodies that fall below this y are destroyed (like
    // Roblox's FallenPartsDestroyHeight). Scripts: world.setFallenHeight.
    bool destroyFallen = false;
    double fallenHeight = 5000;              // world pixels (y grows downwards)
    // Top-down / 2.5D: entities with the same z are drawn by their bottom edge
    // (lower = in front). Scripts: world.setYSort.
    bool ySort = false;
    // Frames per second the game aims for; 0 = the monitor's refresh rate.
    // Physics always steps at a fixed 60 Hz. Scripts: game.setFrameRate.
    int frameRate = 60;

    // Loads <dir>/project.lumen. If the folder has no project file, returns a
    // project with default settings (so any folder can be opened).
    // Returns false only if the file exists but is broken (see *error).
    static bool loadFromFolder(const QString& dir, Project* out, QString* error);

    bool save(QString* error = nullptr) const;

    bool hasProjectFile() const;
    QString projectFilePath() const;
    QString absolute(const QString& relativePath) const;
};

} // namespace lumen
