#include "NewProjectDialog.h"

#include "core/Project.h"

#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QRegularExpression>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>

namespace lumen {

namespace {
constexpr const char* TemplateRoot = ":/templates/default";
constexpr const char* LastLocationKey = "newProject/location";
} // namespace

NewProjectDialog::NewProjectDialog(QWidget* parent)
    : QDialog(parent)
    , m_name(new QLineEdit("My Game"))
    , m_location(new QLineEdit)
    , m_preview(new QLabel)
{
    setWindowTitle("New Project");
    setMinimumWidth(520);

    const QString defaultLocation = QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
                                        .filePath("Lumen2D Projects");
    m_location->setText(QSettings().value(LastLocationKey, defaultLocation).toString());

    auto* browse = new QPushButton("Browse...");
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(this, "Project location", m_location->text());
        if (!dir.isEmpty())
            m_location->setText(QDir::toNativeSeparators(dir));
    });
    auto* locationRow = new QHBoxLayout;
    locationRow->addWidget(m_location, 1);
    locationRow->addWidget(browse);

    m_preview->setObjectName("DimLabel");
    m_preview->setWordWrap(true);

    auto* form = new QFormLayout;
    form->addRow("Name", m_name);
    form->addRow("Location", locationRow);
    form->addRow("", m_preview);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText("Create");
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(buttons);

    connect(m_name, &QLineEdit::textChanged, this, &NewProjectDialog::updatePreview);
    connect(m_location, &QLineEdit::textChanged, this, &NewProjectDialog::updatePreview);
    updatePreview();
    m_name->selectAll();
}

QString NewProjectDialog::targetDir() const
{
    return QDir(m_location->text().trimmed()).filePath(m_name->text().trimmed());
}

void NewProjectDialog::updatePreview()
{
    m_preview->setText("Will be created at: " + QDir::toNativeSeparators(targetDir()));
}

void NewProjectDialog::accept()
{
    const QString name = m_name->text().trimmed();
    static const QRegularExpression badChars(R"([<>:"/\\|?*])");
    if (name.isEmpty() || name.contains(badChars)) {
        QMessageBox::warning(this, "New Project", "Please enter a name without any of these characters: < > : \" / \\ | ? *");
        return;
    }
    const QString dir = targetDir();
    if (QDir(dir).exists() && !QDir(dir).isEmpty()) {
        QMessageBox::warning(this, "New Project", "That folder already exists and isn't empty:\n" + QDir::toNativeSeparators(dir));
        return;
    }

    QString error;
    if (!createProject(dir, name, &error)) {
        QMessageBox::critical(this, "New Project", error);
        return;
    }
    QSettings().setValue(LastLocationKey, m_location->text().trimmed());
    m_createdDir = dir;
    QDialog::accept();
}

bool NewProjectDialog::createProject(const QString& dir, const QString& name, QString* error)
{
    if (!QDir().mkpath(dir)) {
        *error = "Could not create folder " + QDir::toNativeSeparators(dir);
        return false;
    }

    // Copy every file of the template (stored inside the exe as Qt resources).
    QDirIterator it(TemplateRoot, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString src = it.next();
        const QString rel = src.mid(QString(TemplateRoot).length() + 1);
        const QString dst = QDir(dir).filePath(rel);
        QDir().mkpath(QFileInfo(dst).absolutePath());
        if (!QFile::copy(src, dst)) {
            *error = "Could not create " + QDir::toNativeSeparators(dst);
            return false;
        }
        // Files copied out of resources are read-only; make them editable.
        QFile::setPermissions(dst, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadUser | QFile::WriteUser);
    }

    Project p;
    p.rootDir = dir;
    p.name = name;
    return p.save(error);
}

} // namespace lumen
