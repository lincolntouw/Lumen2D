#pragma once
// NewProjectDialog: asks for a starter template, a name and a location, then
// creates the project from resources/templates/<id>/ (compiled into the exe;
// the list is templates() in NewProjectDialog.cpp, the files are in editor.qrc).

#include <QDialog>

class QLineEdit;
class QListWidget;
class QLabel;

namespace lumen {

class NewProjectDialog : public QDialog
{
    Q_OBJECT
public:
    explicit NewProjectDialog(QWidget* parent = nullptr);

    QString createdProjectDir() const { return m_createdDir; }

    // Copies a built-in template into `dir` and writes project.lumen (keeping
    // the template's own settings, like its start scene, if it has one).
    static bool createProject(const QString& dir, const QString& name, const QString& templateId, QString* error);

protected:
    void accept() override;

private:
    void updatePreview();
    QString targetDir() const;

    QListWidget* m_templates;
    QLineEdit* m_name;
    QLineEdit* m_location;
    QLabel* m_preview;
    QString m_createdDir;
};

} // namespace lumen
