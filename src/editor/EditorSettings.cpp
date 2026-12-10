#include "EditorSettings.h"

#include <QSettings>

namespace lumen {

EditorSettings& EditorSettings::instance()
{
    static EditorSettings s;
    return s;
}

void EditorSettings::load()
{
    QSettings q;
    q.beginGroup("settings");
    theme = q.value("theme", "dark").toString() == "light" ? theme::Mode::Light : theme::Mode::Dark;
    fontSize = qBound(6, q.value("fontSize", fontSize).toInt(), 40);
    useTabs = q.value("useTabs", useTabs).toBool();
    indentWidth = qBound(1, q.value("indentWidth", indentWidth).toInt(), 16);
    autocomplete = q.value("autocomplete", autocomplete).toBool();
    tableKeySuggestions = q.value("tableKeySuggestions", tableKeySuggestions).toBool();
    wordWrap = q.value("wordWrap", wordWrap).toBool();
    autoClose = q.value("autoClose", autoClose).toBool();
    typeCheckMode = qBound(0, q.value("typeCheckMode", typeCheckMode).toInt(), 2);
    showLintWarnings = q.value("showLintWarnings", showLintWarnings).toBool();
    saveBeforePlay = q.value("saveBeforePlay", saveBeforePlay).toBool();
    clearOutputOnPlay = q.value("clearOutputOnPlay", clearOutputOnPlay).toBool();
    showLiveExplorerOnPlay = q.value("showLiveExplorerOnPlay", showLiveExplorerOnPlay).toBool();
    q.endGroup();
}

void EditorSettings::save()
{
    QSettings q;
    q.beginGroup("settings");
    q.setValue("theme", theme == theme::Mode::Light ? "light" : "dark");
    q.setValue("fontSize", fontSize);
    q.setValue("useTabs", useTabs);
    q.setValue("indentWidth", indentWidth);
    q.setValue("autocomplete", autocomplete);
    q.setValue("tableKeySuggestions", tableKeySuggestions);
    q.setValue("wordWrap", wordWrap);
    q.setValue("autoClose", autoClose);
    q.setValue("typeCheckMode", typeCheckMode);
    q.setValue("showLintWarnings", showLintWarnings);
    q.setValue("saveBeforePlay", saveBeforePlay);
    q.setValue("clearOutputOnPlay", clearOutputOnPlay);
    q.setValue("showLiveExplorerOnPlay", showLiveExplorerOnPlay);
    q.endGroup();
    emit changed();
}

void EditorSettings::restoreDefaults()
{
    theme = theme::Mode::Dark;
    fontSize = 11;
    useTabs = false;
    indentWidth = 4;
    autocomplete = true;
    tableKeySuggestions = true;
    wordWrap = false;
    autoClose = true;
    typeCheckMode = 1;
    showLintWarnings = true;
    saveBeforePlay = true;
    clearOutputOnPlay = false;
    showLiveExplorerOnPlay = true;
}

} // namespace lumen
