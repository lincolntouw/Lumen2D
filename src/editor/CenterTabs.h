#pragma once
// CenterTabs: the big tabbed area in the middle of the editor - like Studio,
// the first tab is the game Viewport and every opened file gets its own tab:
// scripts (ScriptDocument), scenes (SceneDocument) and image previews.
//
// Tab navigation:
//   Ctrl+Tab / Ctrl+Shift+Tab   most-recently-used switcher (see TabSwitcher)
//   Ctrl+PgDown / Ctrl+PgUp     next / previous tab in tab-bar order
//   Ctrl+W                      close the current tab (MainWindow's File menu)

#include <QPointer>
#include <QSet>
#include <QTabWidget>

class QFileSystemWatcher;
class QTimer;

namespace lumen {

class EditorDocument;
class ScriptDocument;
class SceneDocument;
class TabSwitcher;

class CenterTabs : public QTabWidget
{
    Q_OBJECT
public:
    explicit CenterTabs(QWidget* viewport, QWidget* parent = nullptr);

    void setProjectRoot(const QString& root);

    // Opens (or focuses) a file: text files in a script tab, .scene files in
    // the scene editor, images in a preview tab, anything else in its default
    // Windows app.
    bool openFile(const QString& path);

    ScriptDocument* currentDocument() const;          // current tab if it's a script
    SceneDocument* currentScene() const;              // current tab if it's a scene
    EditorDocument* currentEditorDocument() const;    // script or scene
    QList<ScriptDocument*> documents() const;         // open scripts
    QList<EditorDocument*> editorDocuments() const;   // open scripts and scenes
    bool hasUnsavedChanges() const;

    bool saveCurrent();
    bool saveCurrentAs();
    bool saveAll();
    bool closeTabAt(int index);    // asks to save first; false if the user cancels
    bool closeCurrent() { return closeTabAt(currentIndex()); }
    bool closeAllDocuments();      // false if the user cancels

    void showViewport() { setCurrentIndex(0); }
    void handleRename(const QString& oldPath, const QString& newPath);
    void reloadIfUnmodified(const QString& path);   // file changed on disk (e.g. via Properties)

signals:
    void cursorInfoChanged(const QString& text);   // "Ln 3, Col 7" or ""
    void currentDocumentChanged();
    void sceneOpened(lumen::SceneDocument* scene);   // MainWindow wires it to Properties

protected:
    bool eventFilter(QObject* obj, QEvent* event) override;   // Ctrl+Tab, app-wide

private:
    int indexOfPath(const QString& path) const;
    void updateTabTitle(QWidget* w);
    void emitCursorInfo();
    void touchMru(QWidget* w);
    void openSwitcher(bool backwards);
    void finishSwitch();
    void watch(const QString& path);
    void unwatch(const QString& path);
    void handleDiskChanges();   // files changed outside Studio: reload or ask

    QString m_projectRoot;
    QList<QPointer<QWidget>> m_mru;   // most recently used first
    TabSwitcher* m_switcher;
    bool m_switching = false;
    QFileSystemWatcher* m_watcher;
    QTimer* m_diskTimer;          // batches the watcher's (often repeated) signals
    QSet<QString> m_changedOnDisk;
    bool m_askingAboutDisk = false;
};

} // namespace lumen
