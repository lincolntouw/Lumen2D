#include "CenterTabs.h"

#include "Icons.h"
#include "TabSwitcher.h"
#include "scene/SceneDocument.h"
#include "script/CodeEditor.h"
#include "script/ScriptDocument.h"
#include "script/TypeChecker.h"

#include "core/LogBus.h"

#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QKeyEvent>
#include <QScrollBar>
#include <QTimer>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QTabBar>
#include <QUrl>

namespace lumen {

namespace {

constexpr const char* PathProperty = "lumenPath";

bool isImage(const QString& ext)
{
    static const QStringList exts = {"png", "jpg", "jpeg", "bmp", "gif", "svg"};
    return exts.contains(ext);
}

// Known text formats open directly; unknown ones are sniffed for NUL bytes.
bool isTextFile(const QString& path)
{
    static const QStringList exts = {"luau", "lua", "lumen", "json", "txt", "md", "csv",
                                     "xml", "toml", "ini", "cfg", "yaml", "yml", "glsl"};
    const QString ext = QFileInfo(path).suffix().toLower();
    if (exts.contains(ext))
        return true;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    return !f.read(4096).contains('\0');
}

bool isCtrlTab(const QKeyEvent* k)
{
    return (k->modifiers() & Qt::ControlModifier)
           && (k->key() == Qt::Key_Tab || k->key() == Qt::Key_Backtab);
}

} // namespace

CenterTabs::CenterTabs(QWidget* viewport, QWidget* parent)
    : QTabWidget(parent)
    , m_switcher(new TabSwitcher(this))
    , m_watcher(new QFileSystemWatcher(this))
    , m_diskTimer(new QTimer(this))
{
    // Files changed outside Studio: collect the paths for a moment (editors
    // and QSaveFile often write in several steps), then deal with them.
    m_diskTimer->setSingleShot(true);
    m_diskTimer->setInterval(200);
    connect(m_diskTimer, &QTimer::timeout, this, &CenterTabs::handleDiskChanges);
    connect(m_watcher, &QFileSystemWatcher::fileChanged, this, [this](const QString& path) {
        m_changedOnDisk.insert(QFileInfo(path).absoluteFilePath());
        m_diskTimer->start();
    });

    setDocumentMode(true);
    setMovable(true);
    setTabsClosable(true);
    addTab(viewport, icons::play(), "Viewport");
    tabBar()->setTabButton(0, QTabBar::RightSide, nullptr);   // viewport can't be closed
    tabBar()->setTabButton(0, QTabBar::LeftSide, nullptr);
    touchMru(viewport);

    connect(this, &QTabWidget::tabCloseRequested, this, &CenterTabs::closeTabAt);
    connect(this, &QTabWidget::currentChanged, this, [this] {
        if (!m_switching)
            touchMru(currentWidget());
        emitCursorInfo();
        emit currentDocumentChanged();
    });

    // Ctrl+Tab must work wherever focus is (code editor, Explorer, ...), and
    // before QTabWidget / QPlainTextEdit see it, so filter at the app level.
    qApp->installEventFilter(this);
}

// ---------------------------------------------------------------- tab order

void CenterTabs::touchMru(QWidget* w)
{
    if (!w)
        return;
    m_mru.removeAll(nullptr);
    m_mru.removeAll(QPointer<QWidget>(w));
    m_mru.prepend(w);
}

void CenterTabs::openSwitcher(bool backwards)
{
    m_mru.removeAll(nullptr);
    QList<TabSwitcher::Entry> entries;
    for (const QPointer<QWidget>& w : m_mru) {
        const int idx = indexOf(w);
        if (idx < 0)
            continue;
        const QString path = w->property(PathProperty).toString();
        const QString detail = path.isEmpty() ? QStringLiteral("Game preview")
                             : m_projectRoot.isEmpty() ? QDir::toNativeSeparators(path)
                             : QDir::toNativeSeparators(QDir(m_projectRoot).relativeFilePath(path));
        entries << TabSwitcher::Entry{tabIcon(idx), tabText(idx), detail, idx};
    }
    // Tabs never visited yet (shouldn't happen, but be safe) go at the end.
    for (int i = 0; i < count(); ++i)
        if (!m_mru.contains(QPointer<QWidget>(widget(i))))
            entries << TabSwitcher::Entry{tabIcon(i), tabText(i), {}, i};
    if (entries.size() < 2)
        return;
    m_switcher->popup(entries, backwards ? int(entries.size()) - 1 : 1, this);
}

void CenterTabs::finishSwitch()
{
    const int idx = m_switcher->chosenTab();
    m_switcher->hide();
    if (idx >= 0) {
        setCurrentIndex(idx);
        touchMru(widget(idx));
        if (auto* d = qobject_cast<ScriptDocument*>(widget(idx)))
            d->editor()->setFocus();
        else
            widget(idx)->setFocus();
    }
}

bool CenterTabs::eventFilter(QObject* obj, QEvent* event)
{
    const QEvent::Type t = event->type();
    if ((t == QEvent::KeyPress || t == QEvent::ShortcutOverride || t == QEvent::KeyRelease)
        && window()->isActiveWindow() && isVisible()) {
        auto* k = static_cast<QKeyEvent*>(event);

        if (t == QEvent::ShortcutOverride && isCtrlTab(k)) {
            event->accept();   // we want the KeyPress, not some shortcut
            return true;
        }
        if (t == QEvent::KeyPress && isCtrlTab(k)) {
            const bool back = k->key() == Qt::Key_Backtab || (k->modifiers() & Qt::ShiftModifier);
            if (m_switcher->isVisible())
                m_switcher->step(back ? -1 : 1);
            else
                openSwitcher(back);
            return true;
        }
        if (t == QEvent::KeyPress && m_switcher->isVisible() && k->key() == Qt::Key_Escape) {
            m_switcher->hide();
            return true;
        }
        if (t == QEvent::KeyRelease && m_switcher->isVisible() && k->key() == Qt::Key_Control) {
            finishSwitch();
            return true;
        }
        // Ctrl+PgDown / Ctrl+PgUp: neighbour tabs in tab-bar order.
        if (t == QEvent::KeyPress && k->modifiers() == Qt::ControlModifier
            && (k->key() == Qt::Key_PageDown || k->key() == Qt::Key_PageUp) && count() > 1) {
            const int step = k->key() == Qt::Key_PageDown ? 1 : -1;
            setCurrentIndex((currentIndex() + step + count()) % count());
            return true;
        }
    }
    if (t == QEvent::ApplicationDeactivate && m_switcher->isVisible())
        m_switcher->hide();
    return QTabWidget::eventFilter(obj, event);
}

// ---------------------------------------------------------------- opening

int CenterTabs::indexOfPath(const QString& path) const
{
    const QString wanted = QFileInfo(path).absoluteFilePath();
    for (int i = 1; i < count(); ++i)
        if (QFileInfo(widget(i)->property(PathProperty).toString()).absoluteFilePath()
                .compare(wanted, Qt::CaseInsensitive) == 0)
            return i;
    return -1;
}

bool CenterTabs::openFile(const QString& path)
{
    const int existing = indexOfPath(path);
    if (existing >= 0) {
        setCurrentIndex(existing);
        return true;
    }

    const QFileInfo info(path);
    const QString ext = info.suffix().toLower();

    if (isImage(ext)) {
        auto* label = new QLabel;
        label->setPixmap(QPixmap(path));
        label->setAlignment(Qt::AlignCenter);
        auto* scroll = new QScrollArea;
        scroll->setWidget(label);
        scroll->setWidgetResizable(true);
        scroll->setObjectName("ImagePreview");
        scroll->setProperty(PathProperty, info.absoluteFilePath());
        setCurrentIndex(addTab(scroll, icons::image(), info.fileName()));
        setTabToolTip(currentIndex(), QDir::toNativeSeparators(path));
        return true;
    }

    EditorDocument* doc = nullptr;
    if (ext == "scene") {
        doc = new SceneDocument(info.absoluteFilePath(), m_projectRoot);
    } else if (isTextFile(path)) {
        doc = new ScriptDocument(info.absoluteFilePath());
    } else {
        log().system("No built-in editor for " + info.fileName() + " - opening it with Windows");
        return QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    }

    QString error;
    if (!doc->load(&error)) {
        delete doc;
        QMessageBox::warning(this, "Open File", error);
        return false;
    }
    doc->setProperty(PathProperty, info.absoluteFilePath());
    const int idx = addTab(doc, icons::forFile(info), doc->displayName());
    setTabToolTip(idx, QDir::toNativeSeparators(path));
    connect(doc, &EditorDocument::titleChanged, this, [this, doc] { updateTabTitle(doc); });
    watch(info.absoluteFilePath());
    if (auto* script = qobject_cast<ScriptDocument*>(doc))
        connect(script->editor(), &QPlainTextEdit::cursorPositionChanged, this, &CenterTabs::emitCursorInfo);
    if (auto* scene = qobject_cast<SceneDocument*>(doc))
        emit sceneOpened(scene);
    setCurrentIndex(idx);
    if (auto* script = qobject_cast<ScriptDocument*>(doc))
        script->editor()->setFocus();
    else
        doc->setFocus();
    return true;
}

ScriptDocument* CenterTabs::currentDocument() const
{
    return qobject_cast<ScriptDocument*>(currentWidget());
}

SceneDocument* CenterTabs::currentScene() const
{
    return qobject_cast<SceneDocument*>(currentWidget());
}

EditorDocument* CenterTabs::currentEditorDocument() const
{
    return qobject_cast<EditorDocument*>(currentWidget());
}

QList<ScriptDocument*> CenterTabs::documents() const
{
    QList<ScriptDocument*> out;
    for (int i = 0; i < count(); ++i)
        if (auto* d = qobject_cast<ScriptDocument*>(widget(i)))
            out << d;
    return out;
}

QList<EditorDocument*> CenterTabs::editorDocuments() const
{
    QList<EditorDocument*> out;
    for (int i = 0; i < count(); ++i)
        if (auto* d = qobject_cast<EditorDocument*>(widget(i)))
            out << d;
    return out;
}

bool CenterTabs::hasUnsavedChanges() const
{
    for (EditorDocument* d : editorDocuments())
        if (d->isModified())
            return true;
    return false;
}

// ---------------------------------------------------------------- saving

bool CenterTabs::saveCurrent()
{
    EditorDocument* d = currentEditorDocument();
    if (!d)
        return false;
    QString error;
    if (!d->save(&error)) {
        QMessageBox::warning(this, "Save", error);
        return false;
    }
    return true;
}

bool CenterTabs::saveCurrentAs()
{
    EditorDocument* d = currentEditorDocument();
    if (!d)
        return false;
    const QString path = QFileDialog::getSaveFileName(this, "Save As", d->filePath(), d->saveFilter());
    if (path.isEmpty())
        return false;
    QString error;
    if (!d->saveAs(path, &error)) {
        QMessageBox::warning(this, "Save As", error);
        return false;
    }
    unwatch(d->property(PathProperty).toString());
    d->setProperty(PathProperty, QFileInfo(path).absoluteFilePath());
    setTabToolTip(currentIndex(), QDir::toNativeSeparators(path));
    watch(path);
    return true;
}

bool CenterTabs::saveAll()
{
    bool ok = true;
    for (EditorDocument* d : editorDocuments()) {
        if (!d->isModified())
            continue;
        QString error;
        if (!d->save(&error)) {
            QMessageBox::warning(this, "Save", error);
            ok = false;
        }
    }
    return ok;
}

bool CenterTabs::closeTabAt(int index)
{
    if (index <= 0 || index >= count())
        return false;   // never close the viewport
    QWidget* w = widget(index);
    if (auto* d = qobject_cast<EditorDocument*>(w); d && d->isModified()) {
        setCurrentIndex(index);
        const auto choice = QMessageBox::question(
            this, "Unsaved changes",
            QStringLiteral("Save changes to %1?").arg(QFileInfo(d->filePath()).fileName()),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
        if (choice == QMessageBox::Cancel)
            return false;
        if (choice == QMessageBox::Save) {
            QString error;
            if (!d->save(&error)) {
                QMessageBox::warning(this, "Save", error);
                return false;
            }
        }
    }
    if (qobject_cast<EditorDocument*>(w))
        unwatch(w->property(PathProperty).toString());
    m_mru.removeAll(QPointer<QWidget>(w));
    m_switching = true;   // Qt picks a neighbour tab here; don't count that as "used"
    removeTab(index);
    m_switching = false;
    w->deleteLater();
    // Like VS Code: closing a tab returns to the one used before it.
    m_mru.removeAll(nullptr);
    for (const QPointer<QWidget>& prev : m_mru) {
        if (indexOf(prev) >= 0) {
            setCurrentWidget(prev);
            break;
        }
    }
    return true;
}

bool CenterTabs::closeAllDocuments()
{
    for (int i = count() - 1; i >= 1; --i)
        if (!closeTabAt(i))
            return false;
    return true;
}

void CenterTabs::handleRename(const QString& oldPath, const QString& newPath)
{
    const int idx = indexOfPath(oldPath);
    if (idx < 0)
        return;
    QWidget* w = widget(idx);
    if (qobject_cast<EditorDocument*>(w)) {
        unwatch(oldPath);
        watch(newPath);
    }
    w->setProperty(PathProperty, QFileInfo(newPath).absoluteFilePath());
    if (auto* d = qobject_cast<EditorDocument*>(w))
        d->setFilePath(newPath);
    else
        setTabText(idx, QFileInfo(newPath).fileName());
    setTabToolTip(idx, QDir::toNativeSeparators(newPath));
}

// ---------------------------------------------------------------- changes on disk

void CenterTabs::watch(const QString& path)
{
    if (!path.isEmpty() && QFileInfo::exists(path) && !m_watcher->files().contains(path))
        m_watcher->addPath(path);
}

void CenterTabs::unwatch(const QString& path)
{
    if (!path.isEmpty())
        m_watcher->removePath(QFileInfo(path).absoluteFilePath());
}

// Reloads a document, keeping a script's cursor and scroll position.
static void reloadKeepingPlace(EditorDocument* d)
{
    auto* script = qobject_cast<ScriptDocument*>(d);
    const int cursor = script ? script->editor()->textCursor().position() : 0;
    const int scroll = script ? script->editor()->verticalScrollBar()->value() : 0;
    QString error;
    if (!d->load(&error)) {
        log().error(error);
        return;
    }
    if (script) {
        QTextCursor c = script->editor()->textCursor();
        c.setPosition(std::min(cursor, script->editor()->document()->characterCount() - 1));
        script->editor()->setTextCursor(c);
        script->editor()->verticalScrollBar()->setValue(scroll);
    }
}

void CenterTabs::handleDiskChanges()
{
    if (m_askingAboutDisk) {   // a question is open: try again once it's answered
        m_diskTimer->start();
        return;
    }
    const QSet<QString> paths = std::exchange(m_changedOnDisk, {});
    for (const QString& path : paths) {
        watch(path);   // saving by "write a new file, rename it over" drops the watch
        const int idx = indexOfPath(path);
        auto* d = idx >= 0 ? qobject_cast<EditorDocument*>(widget(idx)) : nullptr;
        if (!d || !QFileInfo::exists(path) || !d->diskDiffers())
            continue;   // not open, deleted (the Explorer handles that) or our own save

        const QString name = QFileInfo(path).fileName();
        if (!d->isModified()) {
            reloadKeepingPlace(d);
            log().system(QStringLiteral("Reloaded %1: it was changed outside Studio").arg(name));
            continue;
        }

        setCurrentIndex(idx);
        m_askingAboutDisk = true;
        QMessageBox box(QMessageBox::Question, "File changed on disk",
                        QStringLiteral("%1 was changed outside Studio, and you have unsaved changes to it.\n\n"
                                       "Reload it from disk (losing your changes), or keep your version?\n"
                                       "If you keep yours, saving will overwrite the other changes.").arg(name),
                        QMessageBox::NoButton, this);
        QAbstractButton* reload = box.addButton("Reload from disk", QMessageBox::AcceptRole);
        QPushButton* keep = box.addButton("Keep my version", QMessageBox::RejectRole);
        box.setDefaultButton(keep);
        box.exec();
        m_askingAboutDisk = false;
        if (box.clickedButton() == reload) {
            reloadKeepingPlace(d);
            log().system(QStringLiteral("Reloaded %1 from disk").arg(name));
        } else {
            d->rememberDisk();   // don't ask again about this version
        }
    }
}

void CenterTabs::reloadIfUnmodified(const QString& path)
{
    const int idx = indexOfPath(path);
    if (idx < 0)
        return;
    if (auto* d = qobject_cast<EditorDocument*>(widget(idx)); d && !d->isModified())
        d->load();
}

void CenterTabs::updateTabTitle(QWidget* w)
{
    const int idx = indexOf(w);
    if (auto* d = qobject_cast<EditorDocument*>(w); d && idx >= 0)
        setTabText(idx, d->displayName());
}

void CenterTabs::emitCursorInfo()
{
    ScriptDocument* d = currentDocument();
    if (!d) {
        emit cursorInfoChanged({});
        return;
    }
    const QTextCursor c = d->editor()->textCursor();
    emit cursorInfoChanged(QStringLiteral("Ln %1, Col %2").arg(c.blockNumber() + 1).arg(c.positionInBlock() + 1));
}

} // namespace lumen

namespace lumen {

void CenterTabs::setProjectRoot(const QString& root)
{
    m_projectRoot = root;
    TypeChecker::instance().setProjectRoot(root);   // require() paths are relative to it
}

} // namespace lumen
