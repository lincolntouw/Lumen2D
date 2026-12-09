#include "LandingPage.h"

#include "core/Icons.h"
#include "RecentProjects.h"

#include "core/Project.h"

#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QImage>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

namespace lumen {

namespace { constexpr int PathRole = Qt::UserRole + 1; }

LandingPage::LandingPage(QWidget* parent)
    : QWidget(parent)
    , m_recent(new QListWidget)
    , m_emptyHint(new QLabel("No recent projects yet.\nCreate a new project to get started."))
{
    // ---- left column: logo + actions
    auto* logo = new QLabel;
    logo->setPixmap(icons::logo().pixmap(56, 56));
    // Colours/fonts for these objectNames are in core/Theme.cpp.
    auto* title = new QLabel("Lumen2D");
    title->setObjectName("BrandTitle");
    auto* subtitle = new QLabel(QStringLiteral("Studio  v%1").arg(LUMEN_VERSION));
    subtitle->setObjectName("DimLabel");

    auto makeButton = [](const QString& text, const QIcon& icon) {
        auto* b = new QPushButton(icon, "  " + text);
        b->setMinimumHeight(38);
        b->setIconSize(QSize(20, 20));
        b->setStyleSheet("QPushButton { text-align: left; padding-left: 12px; }");
        return b;
    };
    auto* newBtn = makeButton("New Project", icons::get("plus"));
    auto* openBtn = makeButton("Open Project...", icons::get("folder-open"));
    auto* folderBtn = makeButton("Open Folder...", icons::get("folder"));
    connect(newBtn, &QPushButton::clicked, this, &LandingPage::newProjectRequested);
    connect(openBtn, &QPushButton::clicked, this, &LandingPage::openProjectRequested);
    connect(folderBtn, &QPushButton::clicked, this, &LandingPage::openFolderRequested);

    auto* left = new QVBoxLayout;
    auto* brand = new QHBoxLayout;
    brand->addWidget(logo);
    auto* brandText = new QVBoxLayout;
    brandText->addWidget(title);
    brandText->addWidget(subtitle);
    brand->addLayout(brandText);
    brand->addStretch();
    left->addLayout(brand);
    left->addSpacing(28);
    left->addWidget(newBtn);
    left->addWidget(openBtn);
    left->addWidget(folderBtn);
    left->addStretch();

    auto* leftPanel = new QWidget;
    leftPanel->setLayout(left);
    leftPanel->setFixedWidth(280);

    // ---- right column: recent projects
    auto* recentTitle = new QLabel("Recent Projects");
    recentTitle->setObjectName("SectionTitle");
    m_recent->setObjectName("RecentList");
    m_recent->setIconSize(QSize(32, 32));
    m_recent->setSpacing(2);
    m_recent->setContextMenuPolicy(Qt::CustomContextMenu);
    m_emptyHint->setObjectName("DimLabel");
    m_emptyHint->setAlignment(Qt::AlignCenter);

    connect(m_recent, &QListWidget::itemActivated, this, [this](QListWidgetItem* item) {
        emit projectChosen(item->data(PathRole).toString());
    });
    connect(m_recent, &QListWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        QListWidgetItem* item = m_recent->itemAt(pos);
        if (!item)
            return;
        QMenu menu;
        menu.addAction(icons::get("folder-open"), "Open", [this, item] { emit projectChosen(item->data(PathRole).toString()); });
        menu.addAction(icons::get("x"), "Remove from list", [this, item] {
            recent::remove(item->data(PathRole).toString());
            refreshRecent();
        });
        menu.exec(m_recent->viewport()->mapToGlobal(pos));
    });

    auto* right = new QVBoxLayout;
    right->addWidget(recentTitle);
    right->addWidget(m_recent, 1);
    right->addWidget(m_emptyHint, 1);

    auto* root = new QHBoxLayout(this);
    root->setContentsMargins(40, 40, 40, 40);
    root->setSpacing(40);
    root->addWidget(leftPanel);
    root->addLayout(right, 1);

    refreshRecent();
}

namespace {

// The project's own icon (project.lumen "icon"), fitted into a square;
// the Lumen2D logo if it has none or it can't be read.
QIcon projectIcon(const Project& p)
{
    if (p.icon.isEmpty())
        return icons::project();
    QImage image(p.absolute(p.icon));
    if (image.isNull())
        return icons::project();
    QPixmap square(64, 64);
    square.fill(Qt::transparent);
    QPainter painter(&square);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    const QImage fitted = image.scaled(square.size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
    painter.drawImage(QPoint((64 - fitted.width()) / 2, (64 - fitted.height()) / 2), fitted);
    return QIcon(square);
}

} // namespace

void LandingPage::refreshRecent()
{
    m_recent->clear();
    for (const QString& dir : recent::list()) {
        Project p;
        QString name = QFileInfo(dir).fileName();
        const bool loaded = Project::loadFromFolder(dir, &p, nullptr);
        if (loaded)
            name = p.name;
        auto* item = new QListWidgetItem(loaded ? projectIcon(p) : icons::project(),
                                         name + "\n" + QDir::toNativeSeparators(dir));
        item->setData(PathRole, dir);
        item->setToolTip(dir);
        m_recent->addItem(item);
    }
    const bool empty = m_recent->count() == 0;
    m_recent->setVisible(!empty);
    m_emptyHint->setVisible(empty);
}

} // namespace lumen
