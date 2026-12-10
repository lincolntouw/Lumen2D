#pragma once
// SettingsDialog: File > Settings (Ctrl+,). Edits EditorSettings.

#include <QDialog>

class QCheckBox;
class QComboBox;
class QSpinBox;

namespace lumen {

class SettingsDialog : public QDialog
{
    Q_OBJECT
public:
    explicit SettingsDialog(QWidget* parent = nullptr);

private:
    void loadFromSettings();
    void applyToSettings();

    QComboBox* m_theme;
    QSpinBox* m_fontSize;
    QComboBox* m_indentWith;
    QSpinBox* m_indentWidth;
    QCheckBox* m_autocomplete;
    QCheckBox* m_tableKeys;
    QCheckBox* m_wordWrap;
    QCheckBox* m_autoClose;
    QComboBox* m_typeCheckMode;
    QCheckBox* m_lintWarnings;
    QCheckBox* m_saveBeforePlay;
    QCheckBox* m_clearOutput;
    QCheckBox* m_showLiveExplorer;
};

} // namespace lumen
