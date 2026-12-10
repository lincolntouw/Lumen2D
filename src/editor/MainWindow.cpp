#include "MainWindow.h"

#include "CenterTabs.h"
#include "EditorSettings.h"
#include "ExplorerPanel.h"
#include "core/Icons.h"
#include "LandingPage.h"
#include "NewProjectDialog.h"
#include "core/widgets/PropertiesPanel.h"
#include "PropertyProviders.h"
#include "RecentProjects.h"
#include "SettingsDialog.h"
#include "ViewportPanel.h"
#include "build/BuildDialog.h"
#include "build/BuildTask.h"
#include "ImageDocument.h"
#include "build/GameBuilder.h"
#include "script/CodeEditor.h"
#include "script/FindBar.h"
#include "script/ScriptDocument.h"

#include "core/GameSession.h"
#include "core/LogBus.h"
#include "core/Theme.h"
#include "core/widgets/CommandBar.h"
#include "core/GameView.h"
#include "core/widgets/LiveExplorer.h"
#include "core/widgets/OutputView.h"
#include "scene/SceneDocument.h"
#include <QPointer>

#include <QApplication>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileInfo>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTextEdit>
#include <QToolBar>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

namespace lumen {

MainWindow::MainWindow()
{
    setWindowIcon(icons::logo());
    setDockOptions(AnimatedDocks | AllowTabbedDocks | AllowNestedDocks);
    setDockNestingEnabled(true);

    createWorkspace();
    createDocks();
    createActions();
    createMenus();
    createToolbar();
    createStatusBar();

    QSettings settings;
    if (!restoreGeometry(settings.value("window/geometry").toByteArray()))
        resize(1400, 860);
    m_workspaceState = settings.value("window/workspaceState").toByteArray();

    connect(&EditorSettings::instance(), &EditorSettings::changed, this, &MainWindow::applySettings);

    showLanding();
    log().system(QStringLiteral("Lumen2D Studio %1 ready").arg(LUMEN_VERSION));
}

// ============================================================== setup

void MainWindow::createWorkspace()
{
    m_landing = new LandingPage;
    m_viewport = new ViewportPanel;
    m_tabs = new CenterTabs(m_viewport);

    m_stack = new QStackedWidget;
    m_stack->addWidget(m_landing);
    m_stack->addWidget(m_tabs);
    setCentralWidget(m_stack);

    connect(m_landing, &LandingPage::newProjectRequested, this, &MainWindow::newProject);
    connect(m_landing, &LandingPage::openProjectRequested, this, &MainWindow::openProjectDialog);
    connect(m_landing, &LandingPage::openFolderRequested, this, &MainWindow::openFolderDialog);
    connect(m_landing, &LandingPage::projectChosen, this, &MainWindow::openProject);

    connect(m_viewport, &ViewportPanel::playStateChanged, this, [this] { updateActions(); updateTitle(); });
    connect(m_tabs, &CenterTabs::currentDocumentChanged, this, &MainWindow::updateActions);
    // Scenes: the selected entity shows in Properties while its tab is active.
    connect(m_tabs, &CenterTabs::currentDocumentChanged, this, [this] {
        if (m_tabs->currentScene())
            showSceneProperties();
        else
            m_properties->clearCustom();
    });
    connect(m_tabs, &CenterTabs::sceneOpened, this, [this](SceneDocument* scene) {
        // Queued: edits made *in* the Properties panel trigger this from inside its own handler.
        connect(scene, &SceneDocument::selectionChanged, this, [this, scene] {
            if (m_tabs->currentScene() == scene)
                showSceneProperties();
        }, Qt::QueuedConnection);
    });
}

void MainWindow::createDocks()
{
    m_explorer = new ExplorerPanel;
    m_properties = new PropertiesPanel;
    m_properties->setPathProvider(propertiesFor);
    m_output = new OutputView;
    m_output->setLinksEnabled(true);
    connect(m_output, &OutputView::locationClicked, this, &MainWindow::openScriptLocation);

    auto makeDock = [this](const QString& title, const QString& objectName, QWidget* content) {
        auto* dock = new QDockWidget(title, this);
        dock->setObjectName(objectName);   // required for saving the layout
        dock->setWidget(content);
        return dock;
    };

    m_explorerDock = makeDock("Explorer", "ExplorerDock", m_explorer);
    m_propertiesDock = makeDock("Properties", "PropertiesDock", m_properties);

    // Output dock: log + a small "Clear" button.
    auto* outputPanel = new QWidget;
    auto* clear = new QToolButton;
    clear->setText("Clear");
    clear->setIcon(icons::get("eraser"));
    clear->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    clear->setAutoRaise(true);
    connect(clear, &QToolButton::clicked, m_output, &QPlainTextEdit::clear);
    auto* outputBar = new QHBoxLayout;
    outputBar->setContentsMargins(4, 2, 4, 2);
    outputBar->addStretch();
    outputBar->addWidget(clear);
    auto* outputLayout = new QVBoxLayout(outputPanel);
    outputLayout->setContentsMargins(0, 0, 0, 0);
    outputLayout->setSpacing(0);
    outputLayout->addLayout(outputBar);
    outputLayout->addWidget(m_output);
    m_outputDock = makeDock("Output", "OutputDock", outputPanel);

    // Live Explorer: the running game's entities, editable. Opens on Play, in
    // front of the Explorer (unless turned off in Settings), and closes on Stop.
    // While playing it can still be opened from the View menu.
    m_liveDock = makeDock("Live Explorer", "LiveExplorerDock", new LiveExplorer(m_viewport->session()));
    m_liveDock->hide();
    connect(m_viewport, &ViewportPanel::playStateChanged, this, [this](bool playing) {
        if (playing) {
            if (!EditorSettings::instance().showLiveExplorerOnPlay)
                return;
            // A layout saved before this dock existed leaves it squeezed in a
            // corner: put it in front of the Explorer, as a tab.
            if (!m_liveDock->isFloating() && tabifiedDockWidgets(m_liveDock).isEmpty())
                tabifyDockWidget(m_explorerDock, m_liveDock);
            m_liveDock->show();
            m_liveDock->raise();
        } else {
            m_liveDock->hide();
        }
    });

    // Command Bar: one line of Luau in the running game. Off until View > Command Bar.
    auto* commandBar = new CommandBar(m_viewport->session());
    m_commandDock = makeDock("Command Bar", "CommandBarDock", commandBar);
    m_commandDock->hide();
    connect(m_commandDock->toggleViewAction(), &QAction::triggered, this, [this, commandBar](bool on) {
        if (!on)
            return;
        // A layout saved before this dock existed leaves it nowhere useful.
        if (!m_commandDock->isFloating() && dockWidgetArea(m_commandDock) == Qt::NoDockWidgetArea) {
            addDockWidget(Qt::BottomDockWidgetArea, m_commandDock);
            splitDockWidget(m_outputDock, m_commandDock, Qt::Vertical);
        }
        m_commandDock->raise();
        commandBar->focusInput();
    });

    resetLayout();

    connect(m_explorer, &ExplorerPanel::fileActivated, m_tabs, &CenterTabs::openFile);
    connect(m_explorer, &ExplorerPanel::selectionChanged, m_properties, &PropertiesPanel::explorerSelectionChanged);
    connect(m_explorer, &ExplorerPanel::fileRenamed, m_tabs, &CenterTabs::handleRename);
    connect(m_properties, &PropertiesPanel::fileRenamed, m_tabs, &CenterTabs::handleRename);
    connect(m_properties, &PropertiesPanel::projectSettingsChanged, this, &MainWindow::reloadProjectSettings);
}

void MainWindow::resetLayout()
{
    // Studio's default: Explorer above Properties on the right, Output at the bottom.
    for (QDockWidget* d : {m_explorerDock, m_propertiesDock, m_outputDock}) {
        d->setFloating(false);
        removeDockWidget(d);
    }
    addDockWidget(Qt::RightDockWidgetArea, m_explorerDock);
    addDockWidget(Qt::RightDockWidgetArea, m_propertiesDock);
    splitDockWidget(m_explorerDock, m_propertiesDock, Qt::Vertical);
    addDockWidget(Qt::BottomDockWidgetArea, m_outputDock);
    removeDockWidget(m_liveDock);
    tabifyDockWidget(m_explorerDock, m_liveDock);
    m_liveDock->setVisible(m_viewport->isPlaying() && EditorSettings::instance().showLiveExplorerOnPlay);
    const bool commandBarOn = m_commandDock->isVisible();
    m_commandDock->setFloating(false);
    removeDockWidget(m_commandDock);
    addDockWidget(Qt::BottomDockWidgetArea, m_commandDock);
    splitDockWidget(m_outputDock, m_commandDock, Qt::Vertical);
    m_commandDock->setVisible(commandBarOn);
    resizeDocks({m_explorerDock}, {320}, Qt::Horizontal);
    resizeDocks({m_outputDock}, {190}, Qt::Vertical);
    if (m_inWorkspace)
        for (QDockWidget* d : {m_explorerDock, m_propertiesDock, m_outputDock})
            d->show();
}

QAction* MainWindow::makeAction(const QString& text, const QKeySequence& keys, const QIcon& icon)
{
    auto* act = new QAction(icon, text, this);
    act->setShortcut(keys);
    return act;
}

void MainWindow::createActions()
{
    createFileActions();
    createEditActions();
    createViewActions();
    createBuildRunActions();
}

void MainWindow::createFileActions()
{
    auto make = [this](const QString& text, const QKeySequence& keys = {}, const QIcon& icon = {}) { return makeAction(text, keys, icon); };
    a.newProject   = make("New Project...", QKeySequence("Ctrl+Shift+N"), icons::project());
    a.openProject  = make("Open Project...", QKeySequence::Open, icons::get("folder-open"));
    a.openFolder   = make("Open Folder...", QKeySequence("Ctrl+K, Ctrl+O"), icons::get("folder"));
    a.openFile     = make("Open File...", QKeySequence("Ctrl+Alt+O"), icons::get("file-open"));
    a.newScript    = make("New Script...", QKeySequence::New, icons::get("file-plus"));
    a.newScene     = make("New Scene...", {}, icons::get("layers"));
    a.closeTab     = make("Close Tab", QKeySequence("Ctrl+W"), icons::get("x"));
    a.newFolder    = make("New Folder...", {}, icons::get("folder-plus"));
    a.save         = make("Save", QKeySequence::Save, icons::get("save"));
    a.saveAs       = make("Save As...", QKeySequence("Ctrl+Alt+S"));
    a.saveAll      = make("Save All", QKeySequence("Ctrl+Shift+S"), icons::get("save-all"));
    a.settings     = make("Settings...", QKeySequence("Ctrl+,"), icons::get("settings"));
    a.closeProject = make("Close Project", {}, icons::get("x"));
    a.exit         = make("Exit", {}, icons::get("log-out"));
    connect(a.newProject, &QAction::triggered, this, &MainWindow::newProject);
    connect(a.openProject, &QAction::triggered, this, &MainWindow::openProjectDialog);
    connect(a.openFolder, &QAction::triggered, this, &MainWindow::openFolderDialog);
    connect(a.openFile, &QAction::triggered, this, &MainWindow::openFileDialog);
    connect(a.newScript, &QAction::triggered, m_explorer, &ExplorerPanel::newScript);
    connect(a.newScene, &QAction::triggered, m_explorer, &ExplorerPanel::newScene);
    connect(a.closeTab, &QAction::triggered, m_tabs, &CenterTabs::closeCurrent);
    connect(a.newFolder, &QAction::triggered, m_explorer, &ExplorerPanel::newFolder);
    connect(a.save, &QAction::triggered, m_tabs, &CenterTabs::saveCurrent);
    connect(a.saveAs, &QAction::triggered, m_tabs, &CenterTabs::saveCurrentAs);
    connect(a.saveAll, &QAction::triggered, m_tabs, &CenterTabs::saveAll);
    connect(a.settings, &QAction::triggered, this, &MainWindow::openSettings);
    connect(a.closeProject, &QAction::triggered, this, [this] { closeProject(); });
    connect(a.exit, &QAction::triggered, this, &QWidget::close);
}

void MainWindow::createEditActions()
{
    auto make = [this](const QString& text, const QKeySequence& keys = {}, const QIcon& icon = {}) { return makeAction(text, keys, icon); };
    a.undo          = make("Undo", QKeySequence::Undo, icons::get("undo"));
    a.redo          = make("Redo", QKeySequence::Redo, icons::get("redo"));
    a.cut           = make("Cut", QKeySequence::Cut, icons::get("scissors"));
    a.copy          = make("Copy", QKeySequence::Copy, icons::get("copy"));
    a.paste         = make("Paste", QKeySequence::Paste, icons::get("clipboard"));
    a.del           = make("Delete", {}, icons::get("trash"));   // no shortcut: Del belongs to the focused panel
    a.selectAll     = make("Select All", QKeySequence::SelectAll, icons::get("select-all"));
    a.find          = make("Find...", QKeySequence::Find, icons::get("search"));
    a.replace       = make("Replace...", QKeySequence("Ctrl+H"), icons::get("replace"));
    a.goToLine      = make("Go to Line...", QKeySequence("Ctrl+G"), icons::get("corner-down-right"));
    a.toggleComment = make("Toggle Comment", QKeySequence("Ctrl+/"), icons::get("comment"));
    a.complete      = make("Show Suggestions\tCtrl+Space", {}, icons::get("sparkles"));   // the editor handles the key itself
    connect(a.complete, &QAction::triggered, this, [this] {
        if (ScriptDocument* d = m_tabs->currentDocument()) { d->editor()->setFocus(); d->editor()->showCompletions(); }
    });
    // In a scene tab, Undo/Redo apply to the scene (unless you're typing in a text field).
    connect(a.undo, &QAction::triggered, this, [this] {
        SceneDocument* s = m_tabs->currentScene();
        if (auto* img = qobject_cast<ImageDocument*>(m_tabs->currentWidget())) { img->undo(); return; }
        if (s && !qobject_cast<QLineEdit*>(QApplication::focusWidget())) s->undo(); else editCommand("undo");
    });
    connect(a.redo, &QAction::triggered, this, [this] {
        SceneDocument* s = m_tabs->currentScene();
        if (auto* img = qobject_cast<ImageDocument*>(m_tabs->currentWidget())) { img->redo(); return; }
        if (s && !qobject_cast<QLineEdit*>(QApplication::focusWidget())) s->redo(); else editCommand("redo");
    });
    connect(a.cut, &QAction::triggered, this, [this] { editCommand("cut"); });
    connect(a.copy, &QAction::triggered, this, [this] { editCommand("copy"); });
    connect(a.paste, &QAction::triggered, this, [this] { editCommand("paste"); });
    connect(a.selectAll, &QAction::triggered, this, [this] { editCommand("selectAll"); });
    connect(a.del, &QAction::triggered, this, &MainWindow::editDelete);
    connect(a.find, &QAction::triggered, this, [this] {
        if (ScriptDocument* d = m_tabs->currentDocument()) d->findBar()->showFind();
    });
    connect(a.replace, &QAction::triggered, this, [this] {
        if (ScriptDocument* d = m_tabs->currentDocument()) d->findBar()->showReplace();
    });
    connect(a.goToLine, &QAction::triggered, this, [this] {
        ScriptDocument* d = m_tabs->currentDocument();
        if (!d)
            return;
        bool ok = false;
        const int line = QInputDialog::getInt(this, "Go to Line", "Line number:",
                                              d->editor()->textCursor().blockNumber() + 1, 1,
                                              d->editor()->blockCount(), 1, &ok);
        if (ok)
            d->editor()->goToLine(line);
    });
    connect(a.toggleComment, &QAction::triggered, this, [this] {
        if (ScriptDocument* d = m_tabs->currentDocument()) d->editor()->toggleComment();
    });
}

void MainWindow::createViewActions()
{
    auto make = [this](const QString& text, const QKeySequence& keys = {}, const QIcon& icon = {}) { return makeAction(text, keys, icon); };
    a.zoomIn      = make("Zoom In", QKeySequence("Ctrl+="), icons::get("zoom-in"));
    a.zoomOut     = make("Zoom Out", QKeySequence("Ctrl+-"), icons::get("zoom-out"));
    a.clearOutput = make("Clear Output", QKeySequence("Ctrl+Shift+L"), icons::get("eraser"));
    a.resetLayout = make("Reset Layout", {}, icons::get("layout"));
    connect(a.zoomIn, &QAction::triggered, this, [this] {
        if (ScriptDocument* d = m_tabs->currentDocument()) d->editor()->zoomIn(1);
        else if (auto* img = qobject_cast<ImageDocument*>(m_tabs->currentWidget())) img->zoomStep(1);
    });
    connect(a.zoomOut, &QAction::triggered, this, [this] {
        if (ScriptDocument* d = m_tabs->currentDocument()) d->editor()->zoomOut(1);
        else if (auto* img = qobject_cast<ImageDocument*>(m_tabs->currentWidget())) img->zoomStep(-1);
    });
    connect(a.clearOutput, &QAction::triggered, m_output, &QPlainTextEdit::clear);
    connect(a.resetLayout, &QAction::triggered, this, &MainWindow::resetLayout);
}

// Build, Run and Help
void MainWindow::createBuildRunActions()
{
    auto make = [this](const QString& text, const QKeySequence& keys = {}, const QIcon& icon = {}) { return makeAction(text, keys, icon); };
    // Build
    a.build      = make("Build Game...", QKeySequence("Ctrl+Shift+B"), icons::build());
    a.buildDemo  = make("Build Demo...", QKeySequence("Ctrl+Alt+B"), icons::get("bug"));
    a.openBuilds = make("Open Builds Folder", {}, icons::get("folder-output"));
    connect(a.build, &QAction::triggered, this, [this] { buildGame(false); });
    connect(a.buildDemo, &QAction::triggered, this, [this] { buildGame(true); });
    connect(a.openBuilds, &QAction::triggered, this, &MainWindow::openBuildsFolder);

    // Run
    a.play         = make("Play", QKeySequence(Qt::Key_F5), icons::play());
    a.stop         = make("Stop", QKeySequence("Shift+F5"), icons::stop());
    a.runLastBuild = make("Run Last Build", QKeySequence("Ctrl+F5"), icons::get("play-circle"));
    a.runInPlayer  = make("Run in Player Window (Demo Mode)", QKeySequence("Ctrl+Shift+F5"), icons::get("monitor-play"));
    connect(a.play, &QAction::triggered, this, &MainWindow::play);
    connect(a.stop, &QAction::triggered, this, &MainWindow::stop);
    connect(a.runLastBuild, &QAction::triggered, this, &MainWindow::runLastBuild);
    connect(a.runInPlayer, &QAction::triggered, this, &MainWindow::runProjectInPlayer);

    // Help
    a.docs  = make("Documentation", QKeySequence(Qt::Key_F1), icons::get("book-open"));
    a.about = make("About Lumen2D", {}, icons::get("info"));
    connect(a.docs, &QAction::triggered, this, &MainWindow::openDocs);
    connect(a.about, &QAction::triggered, this, &MainWindow::showAbout);
}

void MainWindow::createMenus()
{
    QMenu* file = menuBar()->addMenu("&File");
    file->addAction(a.newProject);
    file->addAction(a.openProject);
    file->addAction(a.openFolder);
    file->addAction(a.openFile);
    m_recentMenu = file->addMenu("Recent Projects");
    connect(m_recentMenu, &QMenu::aboutToShow, this, &MainWindow::rebuildRecentMenu);
    file->addSeparator();
    file->addAction(a.newScript);
    file->addAction(a.newScene);
    file->addAction(a.newFolder);
    file->addSeparator();
    file->addAction(a.save);
    file->addAction(a.saveAs);
    file->addAction(a.saveAll);
    file->addAction(a.closeTab);
    file->addSeparator();
    file->addAction(a.settings);
    file->addSeparator();
    file->addAction(a.closeProject);
    file->addAction(a.exit);

    QMenu* edit = menuBar()->addMenu("&Edit");
    edit->addAction(a.undo);
    edit->addAction(a.redo);
    edit->addSeparator();
    edit->addAction(a.cut);
    edit->addAction(a.copy);
    edit->addAction(a.paste);
    edit->addAction(a.del);
    edit->addAction(a.selectAll);
    edit->addSeparator();
    edit->addAction(a.find);
    edit->addAction(a.replace);
    edit->addAction(a.goToLine);
    edit->addAction(a.toggleComment);
    edit->addAction(a.complete);

    QMenu* view = menuBar()->addMenu("&View");
    view->addAction(m_explorerDock->toggleViewAction());
    view->addAction(m_propertiesDock->toggleViewAction());
    view->addAction(m_outputDock->toggleViewAction());
    view->addAction(m_liveDock->toggleViewAction());
    view->addAction(m_commandDock->toggleViewAction());
    view->addSeparator();
    QAction* physicsOutlines = view->addAction("Physics Outlines");
    physicsOutlines->setCheckable(true);
    physicsOutlines->setToolTip("While playing: collision boxes, velocities and joints (Ctrl+3 in demo builds)");
    connect(physicsOutlines, &QAction::toggled, this, [this](bool on) {
        m_viewport->view()->setPhysicsVisible(on);
        m_viewport->view()->setStatsVisible(on);
    });
    view->addSeparator();
    view->addAction(a.zoomIn);
    view->addAction(a.zoomOut);
    view->addAction(a.clearOutput);
    view->addSeparator();
    view->addAction(a.resetLayout);

    QMenu* build = menuBar()->addMenu("&Build");
    build->addAction(a.build);
    build->addAction(a.buildDemo);
    build->addSeparator();
    build->addAction(a.openBuilds);

    QMenu* run = menuBar()->addMenu("&Run");
    run->addAction(a.play);
    run->addAction(a.stop);
    run->addSeparator();
    run->addAction(a.runInPlayer);
    run->addAction(a.runLastBuild);

    QMenu* help = menuBar()->addMenu("&Help");
    help->addAction(a.docs);
    help->addAction(a.about);
}

void MainWindow::createToolbar()
{
    m_toolbar = addToolBar("Main Toolbar");
    m_toolbar->setObjectName("MainToolbar");
    m_toolbar->setMovable(false);
    m_toolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_toolbar->setIconSize(QSize(18, 18));
    m_toolbar->addAction(a.play);
    m_toolbar->addAction(a.stop);
    m_toolbar->addSeparator();
    m_toolbar->addAction(a.build);
    m_toolbar->addAction(a.buildDemo);
    m_toolbar->addSeparator();
    m_toolbar->addAction(a.newScript);
}

void MainWindow::createStatusBar()
{
    m_statusProject = new QLabel;
    m_statusCursor = new QLabel;
    m_buildProgress = new BuildProgressBar;
    statusBar()->addWidget(m_statusProject, 1);
    statusBar()->addPermanentWidget(m_buildProgress);
    statusBar()->addPermanentWidget(m_statusCursor);
    connect(m_buildProgress, &BuildProgressBar::cancelRequested, this, [this] {
        if (m_buildTask)
            m_buildTask->cancel();
    });
    connect(m_tabs, &CenterTabs::cursorInfoChanged, m_statusCursor, &QLabel::setText);
}

// ========================================================== view state

void MainWindow::showLanding()
{
    if (m_inWorkspace)
        m_workspaceState = saveState();
    m_inWorkspace = false;
    m_landing->refreshRecent();
    m_stack->setCurrentWidget(m_landing);
    for (QDockWidget* d : {m_explorerDock, m_propertiesDock, m_outputDock, m_commandDock})
        d->hide();
    m_toolbar->hide();
    updateActions();
    updateTitle();
}

void MainWindow::showWorkspace()
{
    if (!m_inWorkspace) {
        m_inWorkspace = true;
        m_stack->setCurrentWidget(m_tabs);
        // Restore the last dock layout, or fall back to the Studio-like default.
        if (m_workspaceState.isEmpty() || !restoreState(m_workspaceState))
            resetLayout();
        m_toolbar->show();
    }
    updateActions();
    updateTitle();
}

void MainWindow::updateActions()
{
    const bool project = m_hasProject;
    const bool doc = m_tabs->currentDocument() != nullptr;
    const bool anyDoc = m_tabs->currentEditorDocument() != nullptr;
    const bool playing = m_viewport->isPlaying();

    a.newScript->setEnabled(project);
    a.newFolder->setEnabled(project);
    a.newScene->setEnabled(project);
    a.closeTab->setEnabled(m_tabs->currentIndex() > 0);
    a.save->setEnabled(anyDoc);
    a.saveAs->setEnabled(anyDoc);
    a.saveAll->setEnabled(m_inWorkspace);
    a.closeProject->setEnabled(m_inWorkspace);
    for (QAction* act : {a.find, a.replace, a.goToLine, a.toggleComment, a.complete, a.zoomIn, a.zoomOut})
        act->setEnabled(doc);
    a.play->setEnabled(project && !playing);
    a.stop->setEnabled(playing);
    a.build->setEnabled(project && !m_buildTask);       // one build at a time
    a.buildDemo->setEnabled(project && !m_buildTask);
    a.openBuilds->setEnabled(project);
    a.runInPlayer->setEnabled(project);
    a.runLastBuild->setEnabled(!m_lastBuildExe.isEmpty());
}

void MainWindow::updateTitle()
{
    QString title = "Lumen2D Studio";
    if (m_hasProject) {
        title = m_project.name + " - " + title;
        m_statusProject->setText(QDir::toNativeSeparators(m_project.rootDir));
    } else {
        m_statusProject->setText(m_inWorkspace ? "No project open" : "");
    }
    if (m_viewport->isPlaying())
        title += "  [Playing]";
    setWindowTitle(title);
}

void MainWindow::rebuildRecentMenu()
{
    m_recentMenu->clear();
    const QStringList dirs = recent::list();
    if (dirs.isEmpty()) {
        m_recentMenu->addAction("(none)")->setEnabled(false);
        return;
    }
    for (const QString& dir : dirs)
        m_recentMenu->addAction(icons::project(), QDir::toNativeSeparators(dir), this,
                                [this, dir] { openProject(dir); });
}

// ================================================================ File

void MainWindow::newProject()
{
    NewProjectDialog dlg(this);
    if (dlg.exec() == QDialog::Accepted)
        openProject(dlg.createdProjectDir());
}

void MainWindow::openProjectDialog()
{
    const QString file = QFileDialog::getOpenFileName(this, "Open Project", QString(),
                                                      "Lumen2D project (project.lumen)");
    if (!file.isEmpty())
        openProject(QFileInfo(file).absolutePath());
}

void MainWindow::openFolderDialog()
{
    const QString dir = QFileDialog::getExistingDirectory(this, "Open Folder");
    if (!dir.isEmpty())
        openProject(dir);
}

void MainWindow::openFileDialog()
{
    const QString file = QFileDialog::getOpenFileName(
        this, "Open File", m_hasProject ? m_project.rootDir : QString(),
        "Luau scripts (*.luau *.lua);;All files (*)");
    if (file.isEmpty())
        return;
    showWorkspace();   // works without a project too
    m_tabs->openFile(file);
}

bool MainWindow::openProject(const QString& dir)
{
    Project p;
    QString error;
    if (!QDir(dir).exists()) {
        QMessageBox::warning(this, "Open Project", "Folder not found:\n" + QDir::toNativeSeparators(dir));
        recent::remove(dir);
        m_landing->refreshRecent();
        return false;
    }
    if (!Project::loadFromFolder(dir, &p, &error)) {
        QMessageBox::warning(this, "Open Project", error);
        return false;
    }
    if (m_inWorkspace && !closeProject(false))
        return false;

    m_project = p;
    m_hasProject = true;
    recent::add(p.rootDir);

    m_properties->setProject(&m_project);
    m_tabs->setProjectRoot(p.rootDir);
    m_explorer->setRoot(p.rootDir);
    m_viewport->setProjectBackground(p.background);
    showWorkspace();

    log().system("Opened project " + QDir::toNativeSeparators(p.rootDir));

    // types/lumen.d.luau (for VS Code + luau-lsp) is a copy of Studio's API
    // types: keep it matching this version of the engine.
    const QString typesFile = p.absolute("types/lumen.d.luau");
    if (QFile::exists(typesFile)) {
        QFile builtIn(":/api/lumen.d.luau");
        QFile current(typesFile);
        if (builtIn.open(QIODevice::ReadOnly) && current.open(QIODevice::ReadOnly)) {
            const QByteArray latest = builtIn.readAll();
            const bool stale = current.readAll() != latest;
            current.close();
            QSaveFile out(typesFile);
            if (stale && out.open(QIODevice::WriteOnly) && out.write(latest) == latest.size() && out.commit())
                log().system("Updated types/lumen.d.luau to this version of the API");
        }
    }
    if (!p.hasProjectFile())
        log().warning("This folder has no project.lumen, so default settings are used "
                      "(main script: " + p.mainScript + "). See docs/PROJECT_FORMAT.md.");

    const QString main = p.absolute(p.mainScript);
    if (QFile::exists(main))
        m_tabs->openFile(main);
    m_tabs->showViewport();

    updateActions();
    updateTitle();
    return true;
}

bool MainWindow::closeProject(bool returnToLanding)
{
    m_viewport->stop();
    if (!m_tabs->closeAllDocuments())
        return false;
    m_hasProject = false;
    m_project = Project();
    m_properties->setProject(nullptr);
    m_explorer->setRoot({});
    if (returnToLanding)
        showLanding();
    updateActions();
    updateTitle();
    return true;
}

// ================================================================ Edit

void MainWindow::editCommand(const char* method)
{
    QWidget* w = QApplication::focusWidget();
    if (qobject_cast<QLineEdit*>(w) || qobject_cast<QPlainTextEdit*>(w) || qobject_cast<QTextEdit*>(w))
        QMetaObject::invokeMethod(w, method);
    else if (SceneDocument* scene = m_tabs->currentScene())   // cut / copy / paste / selectAll entities
        QMetaObject::invokeMethod(scene, method);
}

void MainWindow::editDelete()
{
    QWidget* w = QApplication::focusWidget();
    if (auto* line = qobject_cast<QLineEdit*>(w)) {
        line->del();
    } else if (auto* text = qobject_cast<QPlainTextEdit*>(w); text && !text->isReadOnly()) {
        text->textCursor().removeSelectedText();
    } else if (w && m_explorer->isAncestorOf(w)) {
        m_explorer->deleteSelected();
    } else if (SceneDocument* scene = m_tabs->currentScene(); scene && w && scene->isAncestorOf(w)) {
        scene->deleteSelected();
    }
}

// =========================================================== Build/Run

void MainWindow::play()
{
    if (!m_hasProject || m_viewport->isPlaying())
        return;
    const EditorSettings& s = EditorSettings::instance();
    if (s.saveBeforePlay)
        m_tabs->saveAll();   // the game runs what's on disk
    if (s.clearOutputOnPlay)
        m_output->clear();
    m_tabs->showViewport();
    m_outputDock->show();
    m_viewport->play(m_project);
}

void MainWindow::stop()
{
    if (m_viewport->isPlaying()) {
        m_viewport->stop();
        log().system("Stopped");
    }
}

void MainWindow::buildGame(bool demo)
{
    if (!m_hasProject)
        return;
    BuildDialog dlg(m_project, demo, this);
    if (dlg.exec() != QDialog::Accepted)
        return;

    // Remember the icon in project.lumen. An image from outside the project is
    // copied into assets/ first, so the project stays self-contained.
    QString icon = dlg.iconPath();
    if (QDir::isAbsolutePath(icon)) {
        const QString rel = QDir(m_project.rootDir).relativeFilePath(icon);
        if (!rel.startsWith("..") && !QDir::isAbsolutePath(rel)) {
            icon = rel;
        } else {
            const QFileInfo src(icon);
            QDir().mkpath(m_project.absolute("assets"));
            QString target = "assets/" + src.fileName();
            for (int n = 2; QFile::exists(m_project.absolute(target)); ++n)
                target = QStringLiteral("assets/%1 (%2).%3").arg(src.completeBaseName()).arg(n).arg(src.suffix());
            if (!QFile::copy(src.absoluteFilePath(), m_project.absolute(target))) {
                QMessageBox::warning(this, "Build", "Couldn't copy the icon into the project's assets folder.");
                return;
            }
            log().system("Copied the icon into the project: " + target);
            icon = target;
        }
    }
    if (icon != m_project.icon) {
        m_project.icon = icon;
        QString error;
        if (!m_project.save(&error))
            log().warning("Couldn't save the icon to project.lumen: " + error);
    }

    m_tabs->saveAll();
    m_outputDock->show();

    // Build on a worker thread; the status bar shows how it's going.
    m_runAfterBuild = dlg.runAfterBuild();
    m_buildTask = new BuildTask(m_project, dlg.options(), this);
    connect(m_buildTask, &BuildTask::progress, m_buildProgress, &BuildProgressBar::setProgress);
    connect(m_buildTask, &BuildTask::finished, this, &MainWindow::buildFinished);
    m_buildProgress->begin(QStringLiteral("Building %1%2").arg(m_project.name, demo ? " (demo)" : ""));
    m_buildTask->start();
    updateActions();
}

void MainWindow::buildFinished(const BuildResult& result)
{
    m_buildTask->deleteLater();
    m_buildTask = nullptr;
    updateActions();

    if (result.cancelled) {
        m_buildProgress->finish(false, "Build cancelled");
        return;
    }
    if (!result.ok) {
        m_buildProgress->finish(false, "Build failed - see Output");
        QMessageBox::warning(this, "Build failed", result.error);
        return;
    }
    m_buildProgress->finish(true, "Built " + QFileInfo(result.exePath).fileName());
    m_lastBuildExe = result.exePath;
    updateActions();
    if (m_runAfterBuild)
        runLastBuild();
}

void MainWindow::runLastBuild()
{
    if (m_lastBuildExe.isEmpty())
        return;
    log().system("Launching " + QDir::toNativeSeparators(m_lastBuildExe));
    if (!QProcess::startDetached(m_lastBuildExe, {}, QFileInfo(m_lastBuildExe).absolutePath()))
        log().error("Could not start " + QDir::toNativeSeparators(m_lastBuildExe));
}

void MainWindow::runProjectInPlayer()
{
    if (!m_hasProject)
        return;
    m_tabs->saveAll();
    const QString player = QDir(GameBuilder::runtimeDir()).filePath("Lumen2DPlayer.exe");
    log().system("Running project in the player (demo mode)");
    if (!QProcess::startDetached(player, {m_project.rootDir, "--demo"}, GameBuilder::runtimeDir()))
        log().error("Could not start " + QDir::toNativeSeparators(player));
}

void MainWindow::openBuildsFolder()
{
    if (!m_hasProject)
        return;
    const QString dir = m_project.absolute("builds");
    if (!QDir(dir).exists()) {
        QMessageBox::information(this, "Builds", "No builds yet. Use Build > Build Game... first.");
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

// ================================================================ Help

void MainWindow::openDocs()
{
    const QString docs = QStringLiteral(LUMEN_DOCS_DIR);
    if (QDir(docs).exists())
        QDesktopServices::openUrl(QUrl::fromLocalFile(docs));
    else
        QMessageBox::information(this, "Documentation", "The docs live in the docs/ folder of the Lumen2D source code.");
}

void MainWindow::showAbout()
{
    QMessageBox::about(this, "About Lumen2D",
                       QStringLiteral("<h3>Lumen2D Studio %1</h3>"
                                      "<p>A small 2D game engine and editor.</p>"
                                      "<p>Built with Qt %2 and Luau.</p>")
                           .arg(LUMEN_VERSION, qVersion()));
}

// ============================================================ Settings

void MainWindow::openSettings()
{
    SettingsDialog dlg(this);
    dlg.exec();
}

void MainWindow::applySettings()
{
    // Re-theme the whole app if needed; editors re-read their own settings.
    if (theme::mode() != EditorSettings::instance().theme)
        theme::apply(*qApp, EditorSettings::instance().theme);
    m_properties->refresh();
}

void MainWindow::reloadProjectSettings()
{
    if (!m_hasProject)
        return;
    Project p;
    QString error;
    if (!Project::loadFromFolder(m_project.rootDir, &p, &error)) {
        log().error(error);
        return;
    }
    m_project = p;
    m_viewport->setProjectBackground(p.background);
    m_tabs->reloadIfUnmodified(p.projectFilePath());
    for (EditorDocument* doc : m_tabs->editorDocuments())
        if (auto* scene = qobject_cast<SceneDocument*>(doc))
            scene->applyProjectSettings(p);
    updateTitle();
    log().system("Project settings updated");
}

void MainWindow::showSceneProperties()
{
    QPointer<SceneDocument> scene = m_tabs->currentScene();
    if (!scene)
        return;
    m_properties->showCustom(scene->selectionTitle(), [scene] {
        return scene ? scene->propertyGroups() : QList<PropertyGroup>{};
    });
}

void MainWindow::openScriptLocation(const QString& path, int line)
{
    if (!m_hasProject)
        return;
    const QString file = QFileInfo(path).isAbsolute() ? path : m_project.absolute(path);
    if (!QFileInfo::exists(file)) {
        log().warning("Can't find " + path + " in this project");
        return;
    }
    if (!m_tabs->openFile(file))
        return;
    if (ScriptDocument* d = m_tabs->currentDocument()) {
        d->editor()->goToLine(line);
        d->editor()->markErrorLine(line);
    }
}

// ============================================================== close

void MainWindow::closeEvent(QCloseEvent* e)
{
    if (!m_tabs->closeAllDocuments()) {
        e->ignore();
        return;
    }
    m_viewport->stop();
    if (m_buildTask) {   // don't leave a half-copied build behind
        m_buildTask->cancel();
        m_buildTask->wait();
    }

    QSettings settings;
    settings.setValue("window/geometry", saveGeometry());
    settings.setValue("window/workspaceState", m_inWorkspace ? saveState() : m_workspaceState);
    e->accept();
}

} // namespace lumen
