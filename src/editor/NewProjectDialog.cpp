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
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>

namespace lumen {

namespace {
constexpr const char* LastLocationKey = "newProject/location";
constexpr const char* LastTemplateKey = "newProject/template";

// Starter templates, in the order they're listed. Their files are in
// resources/templates/<id>/ (listed in editor.qrc).
struct Template { const char* id; const char* title; const char* description; };
const Template templates[] = {
    {"default", "Basic", "A box you move with the arrow keys, a few spinning shapes, and comments to get you started."},
    {"platformer", "Platformer", "Run and jump with physics, collect coins, a camera that follows you and a coin counter fixed to the screen."},
    {"featuredemo", "Feature Demo", "The full showcase: a scene made in Studio, physics crates, joints, a wrecking ball, a lift, extra windows and more."},
    {"empty", "Empty", "Just an empty main script."},
};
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

    // Starter templates: the title, and what's in it underneath.
    m_templates = new QListWidget;
    m_templates->setSpacing(2);
    m_templates->setWordWrap(true);
    const QString lastTemplate = QSettings().value(LastTemplateKey, "default").toString();
    for (const Template& t : templates) {
        auto* item = new QListWidgetItem(QStringLiteral("%1\n%2").arg(t.title, t.description));
        item->setData(Qt::UserRole, QString(t.id));
        item->setToolTip(t.description);
        m_templates->addItem(item);
        if (lastTemplate == t.id)
            m_templates->setCurrentItem(item);
    }
    if (!m_templates->currentItem())
        m_templates->setCurrentRow(0);
    m_templates->setMinimumHeight(4 * (2 * fontMetrics().height() + 16));
    connect(m_templates, &QListWidget::itemDoubleClicked, this, &NewProjectDialog::accept);

    auto* form = new QFormLayout;
    form->addRow("Template", m_templates);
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
    const QString templateId = m_templates->currentItem()
        ? m_templates->currentItem()->data(Qt::UserRole).toString() : QStringLiteral("default");
    if (!createProject(dir, name, templateId, &error)) {
        QMessageBox::critical(this, "New Project", error);
        return;
    }
    QSettings().setValue(LastLocationKey, m_location->text().trimmed());
    QSettings().setValue(LastTemplateKey, templateId);
    m_createdDir = dir;
    QDialog::accept();
}

bool NewProjectDialog::createProject(const QString& dir, const QString& name, const QString& templateId, QString* error)
{
    const QString TemplateRoot = ":/templates/" + templateId;
    if (!QDir(TemplateRoot).exists()) {
        *error = "Unknown template: " + templateId;
        return false;
    }
    if (!QDir().mkpath(dir)) {
        *error = "Could not create folder " + QDir::toNativeSeparators(dir);
        return false;
    }

    // Copy every file of the template (stored inside the exe as Qt resources).
    QDirIterator it(TemplateRoot, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString src = it.next();
        const QString rel = src.mid(TemplateRoot.length() + 1);
        const QString dst = QDir(dir).filePath(rel);
        QDir().mkpath(QFileInfo(dst).absolutePath());
        if (!QFile::copy(src, dst)) {
            *error = "Could not create " + QDir::toNativeSeparators(dst);
            return false;
        }
        // Files copied out of resources are read-only; make them editable.
        QFile::setPermissions(dst, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadUser | QFile::WriteUser);
    }

    // Keep the template's own project settings (start scene, window size, icon, ...).
    Project p;
    QString loadError;
    if (!Project::loadFromFolder(dir, &p, &loadError))
        p = Project();
    p.rootDir = dir;
    p.name = name;
    return p.save(error);
}

} // namespace lumen
