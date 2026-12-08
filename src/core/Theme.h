#pragma once
// Theme: the dark / light look shared by the editor and the player's debug
// windows. ALL UI colours live in Theme.cpp (darkColors / lightColors) so a
// restyle never means hunting through widget code.
//
// Widgets should prefer the application palette or the global stylesheet
// (rules keyed by objectName, e.g. QLabel#DimLabel). Code that paints by hand
// (code editor gutter, syntax colours, Output) reads theme::colors().

#include <QColor>

class QApplication;

namespace lumen::theme {

enum class Mode { Dark, Light };

struct Colors
{
    // general UI
    QColor window, base, alt, button, text, dimText, border, header, hover, accent;
    // code editor
    QColor editorBg, editorText, editorSelection, currentLine, gutterText, gutterCurrent;
    // syntax
    QColor synKeyword, synBuiltin, synNumber, synString, synComment, synFunction;
    // Output log
    QColor logInfo, logWarning, logError, logSystem, logTime;
};

// Applies palette + stylesheet to the whole app. Safe to call again at runtime.
void apply(QApplication& app, Mode mode);
inline void applyDark(QApplication& app) { apply(app, Mode::Dark); }

Mode mode();
const Colors& colors();   // colours of the currently applied theme

} // namespace lumen::theme
