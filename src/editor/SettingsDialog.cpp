#include "SettingsDialog.h"

#include "EditorSettings.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace lumen {

SettingsDialog::SettingsDialog(QWidget* parent)
    : QDialog(parent)
    , m_theme(new QComboBox)
    , m_fontSize(new QSpinBox)
    , m_indentWith(new QComboBox)
    , m_indentWidth(new QSpinBox)
    , m_autocomplete(new QCheckBox("Show autocomplete suggestions while typing"))
    , m_tableKeys(new QCheckBox("Always list the allowed keys when starting a new key in a table"))
    , m_wordWrap(new QCheckBox("Wrap long lines"))
    , m_autoClose(new QCheckBox("Close brackets and quotes automatically"))
    , m_typeCheckMode(new QComboBox)
    , m_lintWarnings(new QCheckBox("Show lint warnings (unused variables, unreachable code, ...)"))
    , m_saveBeforePlay(new QCheckBox("Save all scripts before Play"))
    , m_clearOutput(new QCheckBox("Clear Output when Play starts"))
    , m_showLiveExplorer(new QCheckBox("Show Live Explorer when playing"))
{
    setWindowTitle("Settings");
    setMinimumWidth(420);

    m_theme->addItems({"Dark", "Light"});
    m_fontSize->setRange(6, 40);
    m_fontSize->setSuffix(" pt");
    m_indentWith->addItems({"Spaces", "Tabs"});
    m_indentWidth->setRange(1, 16);

    auto* appearance = new QGroupBox("Appearance");
    auto* appearanceForm = new QFormLayout(appearance);
    appearanceForm->addRow("Theme", m_theme);
    appearanceForm->addRow("Editor font size", m_fontSize);

    auto* editor = new QGroupBox("Script Editor");
    auto* editorForm = new QFormLayout(editor);
    editorForm->addRow("Indent with", m_indentWith);
    editorForm->addRow("Indent / tab width", m_indentWidth);
    editorForm->addRow(m_autocomplete);
    m_tableKeys->setToolTip("After { , or a new line in a table like world.spawn({ ... }) or Joint.chain(a, nil, { ... }),\n"
                            "show the keys it takes (with their docs) before you type anything.\n"
                            "Keys you already wrote in that table are left out.");
    editorForm->addRow(m_tableKeys);
    connect(m_autocomplete, &QCheckBox::toggled, m_tableKeys, &QWidget::setEnabled);
    editorForm->addRow(m_wordWrap);
    editorForm->addRow(m_autoClose);

    m_typeCheckMode->addItems({"No checking  (--!nocheck)", "Nonstrict  (--!nonstrict, default)", "Strict  (--!strict)"});
    auto* typing = new QGroupBox("Type Checking");
    auto* typingForm = new QFormLayout(typing);
    typingForm->addRow("Default mode for scripts", m_typeCheckMode);
    auto* typingHint = new QLabel("A script can choose its own mode by starting with a\n"
                                  "--!strict, --!nonstrict or --!nocheck comment.");
    typingHint->setEnabled(false);
    typingForm->addRow(typingHint);
    typingForm->addRow(m_lintWarnings);

    auto* play = new QGroupBox("Play");
    auto* playForm = new QFormLayout(play);
    playForm->addRow(m_saveBeforePlay);
    playForm->addRow(m_clearOutput);
    playForm->addRow(m_showLiveExplorer);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel
                                         | QDialogButtonBox::Apply | QDialogButtonBox::RestoreDefaults);
    connect(buttons, &QDialogButtonBox::accepted, this, [this] { applyToSettings(); accept(); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons->button(QDialogButtonBox::Apply), &QPushButton::clicked, this, &SettingsDialog::applyToSettings);
    connect(buttons->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, this, [this] {
        EditorSettings::instance().restoreDefaults();
        EditorSettings::instance().save();
        loadFromSettings();
    });

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(appearance);
    layout->addWidget(editor);
    layout->addWidget(typing);
    layout->addWidget(play);
    layout->addStretch();
    layout->addWidget(buttons);

    loadFromSettings();
}

void SettingsDialog::loadFromSettings()
{
    const EditorSettings& s = EditorSettings::instance();
    m_theme->setCurrentIndex(s.theme == theme::Mode::Light ? 1 : 0);
    m_fontSize->setValue(s.fontSize);
    m_indentWith->setCurrentIndex(s.useTabs ? 1 : 0);
    m_indentWidth->setValue(s.indentWidth);
    m_autocomplete->setChecked(s.autocomplete);
    m_tableKeys->setChecked(s.tableKeySuggestions);
    m_tableKeys->setEnabled(s.autocomplete);
    m_wordWrap->setChecked(s.wordWrap);
    m_autoClose->setChecked(s.autoClose);
    m_typeCheckMode->setCurrentIndex(s.typeCheckMode);
    m_lintWarnings->setChecked(s.showLintWarnings);
    m_saveBeforePlay->setChecked(s.saveBeforePlay);
    m_clearOutput->setChecked(s.clearOutputOnPlay);
    m_showLiveExplorer->setChecked(s.showLiveExplorerOnPlay);
}

void SettingsDialog::applyToSettings()
{
    EditorSettings& s = EditorSettings::instance();
    s.theme = m_theme->currentIndex() == 1 ? theme::Mode::Light : theme::Mode::Dark;
    s.fontSize = m_fontSize->value();
    s.useTabs = m_indentWith->currentIndex() == 1;
    s.indentWidth = m_indentWidth->value();
    s.autocomplete = m_autocomplete->isChecked();
    s.tableKeySuggestions = m_tableKeys->isChecked();
    s.wordWrap = m_wordWrap->isChecked();
    s.autoClose = m_autoClose->isChecked();
    s.typeCheckMode = m_typeCheckMode->currentIndex();
    s.showLintWarnings = m_lintWarnings->isChecked();
    s.saveBeforePlay = m_saveBeforePlay->isChecked();
    s.clearOutputOnPlay = m_clearOutput->isChecked();
    s.showLiveExplorerOnPlay = m_showLiveExplorer->isChecked();
    s.save();
}

} // namespace lumen
