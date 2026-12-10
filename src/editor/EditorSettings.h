#pragma once
// EditorSettings: user preferences (File > Settings), saved with QSettings.
//
// Usage:
//   auto& s = EditorSettings::instance();
//   if (s.useTabs) ...
//   connect(&s, &EditorSettings::changed, this, &MyWidget::applySettings);
//
// To add a setting: add a field here, load/save it in EditorSettings.cpp,
// add a control in SettingsDialog.cpp, and react to `changed` where needed.

#include "core/Theme.h"

#include <QObject>

namespace lumen {

class EditorSettings : public QObject
{
    Q_OBJECT
public:
    static EditorSettings& instance();

    // Appearance
    theme::Mode theme = theme::Mode::Dark;
    int fontSize = 11;               // script editor, points

    // Script editor
    bool useTabs = false;            // indent with \t instead of spaces
    int indentWidth = 4;             // spaces per indent / visual tab width
    bool autocomplete = true;
    bool tableKeySuggestions = true; // open the list of allowed keys right after { , or a new line in a typed table
    bool wordWrap = false;
    bool autoClose = true;           // type ( [ { " ' and get the closing one too

    // Type checking (script/TypeChecker). Scripts can override the mode with
    // a first-line --!strict / --!nonstrict / --!nocheck comment.
    int typeCheckMode = 1;           // 0 = no check, 1 = nonstrict, 2 = strict
    bool showLintWarnings = true;    // yellow squiggles for unused variables etc.

    // Play
    bool saveBeforePlay = true;
    bool clearOutputOnPlay = false;
    bool showLiveExplorerOnPlay = true;  // open the Live Explorer dock when Play starts

    void load();
    void save();                     // also emits changed()
    void restoreDefaults();

    QString indentUnit() const { return useTabs ? QStringLiteral("\t") : QString(indentWidth, ' '); }

signals:
    void changed();

private:
    EditorSettings() = default;
};

} // namespace lumen
