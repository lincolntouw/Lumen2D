#pragma once
// BuildDialog: Build > Build Game... / Build Demo...
// Lets you pick the output folder, the exe icon, demo vs release, and "run after build".

#include "GameBuilder.h"

#include <QDialog>

class QCheckBox;
class QLabel;
class QLineEdit;

namespace lumen {

class BuildDialog : public QDialog
{
    Q_OBJECT
public:
    BuildDialog(const Project& project, bool demo, QWidget* parent = nullptr);

    BuildOptions options() const;
    bool runAfterBuild() const;
    // The icon as typed or picked: relative to the project, absolute if it's
    // outside the project (MainWindow copies it in), or empty for no icon.
    QString iconPath() const;

private:
    void updateIconPreview();

    const Project& m_project;
    QLineEdit* m_output;
    QLineEdit* m_icon;
    QLabel* m_iconPreview;
    QCheckBox* m_demo;
    QCheckBox* m_run;
    bool m_outputEdited = false;
};

} // namespace lumen
