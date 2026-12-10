#include "BuildDialog.h"

#include "core/Project.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPixmap>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>

namespace lumen {

BuildDialog::BuildDialog(const Project& project, bool demo, QWidget* parent)
    : QDialog(parent)
    , m_project(project)
    , m_output(new QLineEdit)
    , m_icon(new QLineEdit)
    , m_iconPreview(new QLabel)
    , m_demo(new QCheckBox("Demo build"))
    , m_run(new QCheckBox("Run the game after building"))
{
    setWindowTitle(demo ? "Build Demo" : "Build Game");
    setMinimumWidth(560);

    m_output->setText(QDir::toNativeSeparators(GameBuilder::defaultOutputDir(project, demo)));
    connect(m_output, &QLineEdit::textEdited, this, [this] { m_outputEdited = true; });

    auto* browse = new QPushButton("Browse...");
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(this, "Output folder", m_output->text());
        if (!dir.isEmpty()) {
            m_output->setText(QDir::toNativeSeparators(dir));
            m_outputEdited = true;
        }
    });
    auto* outputRow = new QHBoxLayout;
    outputRow->addWidget(m_output, 1);
    outputRow->addWidget(browse);

    // Icon: any image in (or outside) the project; previewed at taskbar size.
    m_icon->setText(QDir::toNativeSeparators(project.icon));
    m_icon->setPlaceholderText("No icon (the default Windows one)");
    m_icon->setClearButtonEnabled(true);
    m_iconPreview->setFixedSize(36, 36);
    m_iconPreview->setAlignment(Qt::AlignCenter);
    connect(m_icon, &QLineEdit::textChanged, this, &BuildDialog::updateIconPreview);
    auto* browseIcon = new QPushButton("Browse...");
    connect(browseIcon, &QPushButton::clicked, this, [this] {
        const QString current = m_icon->text().trimmed();
        const QString start = current.isEmpty() ? m_project.absolute("assets")
                                                : QDir(m_project.rootDir).absoluteFilePath(QDir::fromNativeSeparators(current));
        const QString file = QFileDialog::getOpenFileName(
            this, "Choose an icon image", start,
            "Images (*.png *.jpg *.jpeg *.bmp *.ico *.webp *.gif);;All files (*)");
        if (file.isEmpty())
            return;
        const QString rel = QDir(m_project.rootDir).relativeFilePath(file);
        m_icon->setText(QDir::toNativeSeparators(rel.startsWith("..") || QDir::isAbsolutePath(rel) ? file : rel));
    });
    auto* iconRow = new QHBoxLayout;
    iconRow->addWidget(m_iconPreview);
    iconRow->addWidget(m_icon, 1);
    iconRow->addWidget(browseIcon);
    updateIconPreview();

    m_demo->setChecked(demo);
    m_run->setChecked(QSettings().value("build/runAfter", true).toBool());
    // Keep the default folder name in sync with the demo checkbox.
    connect(m_demo, &QCheckBox::toggled, this, [this](bool on) {
        setWindowTitle(on ? "Build Demo" : "Build Game");
        if (!m_outputEdited)
            m_output->setText(QDir::toNativeSeparators(GameBuilder::defaultOutputDir(m_project, on)));
    });

    auto* demoHelp = new QLabel(
        "Demo builds include debug keybinds:  F1 help  •  Ctrl+1 Output  •  "
        "Ctrl+2 Live Explorer  •  Ctrl+3 FPS  •  Ctrl+4 Command Bar  •  Ctrl+P pause  •  Ctrl+R restart");
    demoHelp->setWordWrap(true);
    demoHelp->setObjectName("DimLabel");
    demoHelp->setContentsMargins(20, 0, 0, 0);

    auto* form = new QFormLayout;
    form->addRow("Game", new QLabel(QStringLiteral("<b>%1</b> &nbsp; → &nbsp; %2")
                                        .arg(project.name.toHtmlEscaped(),
                                             GameBuilder::exeNameFor(project).toHtmlEscaped())));
    form->addRow("Output folder", outputRow);
    form->addRow("Icon", iconRow);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText("Build");
    connect(buttons, &QDialogButtonBox::accepted, this, [this] {
        const QString icon = iconPath();
        if (!icon.isEmpty() && QImageReader(QDir(m_project.rootDir).absoluteFilePath(icon)).read().isNull()) {
            QMessageBox::warning(this, "Icon", QDir::toNativeSeparators(icon) + " isn't an image Lumen2D can read.");
            return;
        }
        QSettings().setValue("build/runAfter", m_run->isChecked());
        accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addSpacing(6);
    layout->addWidget(m_demo);
    layout->addWidget(demoHelp);
    layout->addWidget(m_run);
    layout->addSpacing(6);
    layout->addWidget(buttons);
}

BuildOptions BuildDialog::options() const
{
    return {QDir::fromNativeSeparators(m_output->text().trimmed()), m_demo->isChecked()};
}

QString BuildDialog::iconPath() const
{
    return QDir::fromNativeSeparators(m_icon->text().trimmed());
}

void BuildDialog::updateIconPreview()
{
    const QString icon = iconPath();
    const QImage image = icon.isEmpty() ? QImage()
                                        : QImageReader(QDir(m_project.rootDir).absoluteFilePath(icon)).read();
    if (image.isNull()) {
        m_iconPreview->setPixmap({});
        m_iconPreview->setText(icon.isEmpty() ? "" : "?");
        m_iconPreview->setToolTip(icon.isEmpty() ? "" : "Can't read this image");
        return;
    }
    const qreal dpr = devicePixelRatioF();
    QPixmap pm = QPixmap::fromImage(image.scaled(QSize(32, 32) * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    pm.setDevicePixelRatio(dpr);
    m_iconPreview->setPixmap(pm);
    m_iconPreview->setToolTip(QStringLiteral("%1 × %2").arg(image.width()).arg(image.height()));
}

bool BuildDialog::runAfterBuild() const
{
    return m_run->isChecked();
}

} // namespace lumen
