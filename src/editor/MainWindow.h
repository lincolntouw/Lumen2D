#pragma once
// MainWindow: the editor shell.
//   - menu bar (File / Edit / View / Build / Run / Help), always visible
//   - a stacked central area: LandingPage  <->  workspace (CenterTabs)
//   - dock panels: Explorer, Properties, Output (hidden on the landing page)
//
// Menus/actions are created in MainWindow.cpp: createActions() + createMenus().
// To add a menu item, add a QAction there and connect it to a method here.

#include "build/GameBuilder.h"
#include "core/Project.h"

#include <QMainWindow>

class QDockWidget;
class QLabel;
class QStackedWidget;
class QToolBar;

namespace lumen {

class BuildProgressBar;
class BuildTask;
class CenterTabs;
class ExplorerPanel;
class LandingPage;
class OutputView;
class PropertiesPanel;
class ViewportPanel;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    MainWindow();

    bool openProject(const QString& dir);

protected:
    void closeEvent(QCloseEvent* e) override;

private:
    // setup
    void createWorkspace();
    void createDocks();
    void createActions();
    void createFileActions();
    void createEditActions();
    void createViewActions();
    void createBuildRunActions();
    QAction* makeAction(const QString& text, const QKeySequence& keys = {}, const QIcon& icon = {});
    void createMenus();
    void createToolbar();
    void createStatusBar();

    // view state
    void showLanding();
    void showWorkspace();
    void resetLayout();
    void updateActions();
    void updateTitle();
    void rebuildRecentMenu();

    // File
    void newProject();
    void openProjectDialog();
    void openFolderDialog();
    void openFileDialog();
    bool closeProject(bool returnToLanding = true);

    // Edit (dispatched to whichever text widget has focus)
    void editCommand(const char* method);
    void editDelete();

    // Build / Run
    void play();
    void stop();
    void buildGame(bool demo);
    void buildFinished(const BuildResult& result);
    void runLastBuild();
    void runProjectInPlayer();
    void openBuildsFolder();

    // Help
    void openDocs();
    void showAbout();

    // Settings / properties
    void openSettings();
    void applySettings();
    void reloadProjectSettings();   // project.lumen was edited (e.g. in Properties)
    void openScriptLocation(const QString& path, int line);   // clicked in Output
    void showSceneProperties();    // selected scene entity -> Properties panel

    Project m_project;
    bool m_hasProject = false;
    bool m_inWorkspace = false;
    QByteArray m_workspaceState;   // dock layout, remembered while on the landing page
    QString m_lastBuildExe;
    BuildTask* m_buildTask = nullptr;          // the build running in the background, if any
    bool m_runAfterBuild = false;

    QStackedWidget* m_stack = nullptr;
    LandingPage* m_landing = nullptr;
    ViewportPanel* m_viewport = nullptr;
    CenterTabs* m_tabs = nullptr;
    ExplorerPanel* m_explorer = nullptr;
    PropertiesPanel* m_properties = nullptr;
    OutputView* m_output = nullptr;
    QDockWidget* m_explorerDock = nullptr;
    QDockWidget* m_propertiesDock = nullptr;
    QDockWidget* m_outputDock = nullptr;
    QDockWidget* m_liveDock = nullptr;     // Live Explorer: shown while playing
    QDockWidget* m_commandDock = nullptr;  // Command Bar (View menu): Luau in the running game
    QToolBar* m_toolbar = nullptr;
    QLabel* m_statusProject = nullptr;
    QLabel* m_statusCursor = nullptr;
    BuildProgressBar* m_buildProgress = nullptr;
    QMenu* m_recentMenu = nullptr;

    struct Actions {
        QAction *newProject, *openProject, *openFolder, *openFile, *newScript, *newScene, *newFolder,
            *closeTab, *save, *saveAs, *saveAll, *settings, *closeProject, *exit;
        QAction *undo, *redo, *cut, *copy, *paste, *del, *selectAll, *find, *replace,
            *goToLine, *toggleComment, *complete;
        QAction *zoomIn, *zoomOut, *clearOutput, *resetLayout;
        QAction *build, *buildDemo, *openBuilds;
        QAction *play, *stop, *runLastBuild, *runInPlayer;
        QAction *docs, *about;
    } a{};
};

} // namespace lumen
