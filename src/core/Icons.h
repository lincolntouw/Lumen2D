#pragma once
// Icons: line icons in the style of lucide.dev (24x24 grid, 2px round strokes),
// stored as tiny SVG snippets in Icons.cpp and drawn at any size.
//
//   icons::get("save")                 tinted with the theme's text colour
//   icons::get("folder", "#e8b54d")    fixed colour (used for file types)
//
// Untinted icons follow the light/dark theme automatically (the colour is
// picked when the icon is painted). To add one, add an entry to the table at
// the top of Icons.cpp - its body is the inside of a 24x24 lucide-style <svg>.
// You can paste real lucide icons there too (they're ISC licensed).

#include <QColor>
#include <QFileInfo>
#include <QIcon>
#include <QStringList>

namespace lumen::icons {

QIcon get(const QString& name, const QColor& tint = QColor());
QStringList names();   // every icon in the table, e.g. for a preview

// File-type icons, coloured so they're easy to tell apart in the Explorer.
QIcon folder();
QIcon script();
QIcon image();
QIcon audio();
QIcon scene();
QIcon project();
QIcon file();

// Common actions (also available via get()).
QIcon play();
QIcon stop();
QIcon build();
QIcon logo();      // the Lumen2D app icon (filled, not a line icon)

// Picks the icon for a file or folder in the Explorer.
QIcon forFile(const QFileInfo& info);

} // namespace lumen::icons
