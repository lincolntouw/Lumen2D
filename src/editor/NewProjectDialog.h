#pragma once
// NewProjectDialog: asks for a name + location, then creates the project
// from the template in resources/templates/default/.

#include <QDialog>

class QLineEdit;
class QLabel;

namespace lumen {

class NewProjectDialog : public QDialog
{
    Q_OBJECT
public:
    explicit NewProjectDialog(QWidget* parent = nullptr);

    QString createdProjectDir() const { return m_createdDir; }

    // Copies the built-in template into `dir` and writes project.lumen.
    static bool createProject(const QString& dir, const QString& name, QString* error);

protected:
    void accept() override;

private:
    void updatePreview();
    QString targetDir() const;

    QLineEdit* m_name;
    QLineEdit* m_location;
    QLabel* m_preview;
    QString m_createdDir;
};

} // namespace lumen
