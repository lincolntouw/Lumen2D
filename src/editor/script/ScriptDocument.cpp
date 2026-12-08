#include "ScriptDocument.h"

#include "CodeEditor.h"
#include "FindBar.h"
#include "LuauHighlighter.h"

#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QVBoxLayout>

namespace lumen {

ScriptDocument::ScriptDocument(const QString& filePath, QWidget* parent)
    : EditorDocument(parent)
    , m_path(filePath)
    , m_editor(new CodeEditor)
    , m_findBar(new FindBar(m_editor))
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_editor);
    layout->addWidget(m_findBar);
    m_editor->setFilePath(filePath);

    const QString ext = QFileInfo(filePath).suffix().toLower();
    if (ext == "luau" || ext == "lua")
        new LuauHighlighter(m_editor->document());

    connect(m_editor->document(), &QTextDocument::modificationChanged, this, &ScriptDocument::titleChanged);
}

bool ScriptDocument::load(QString* error)
{
    QFile file(m_path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = "Cannot open " + m_path;
        return false;
    }
    m_editor->setPlainText(QString::fromUtf8(file.readAll()));
    m_editor->document()->setModified(false);
    rememberDisk();
    return true;
}

bool ScriptDocument::save(QString* error)
{
    QSaveFile file(m_path);   // writes to a temp file first: no half-written scripts
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) *error = "Cannot write " + m_path;
        return false;
    }
    file.write(m_editor->toPlainText().toUtf8());
    if (!file.commit()) {
        if (error) *error = "Cannot save " + m_path;
        return false;
    }
    m_editor->document()->setModified(false);
    rememberDisk();
    return true;
}

bool ScriptDocument::saveAs(const QString& newPath, QString* error)
{
    const QString old = m_path;
    m_path = newPath;
    if (!save(error)) {
        m_path = old;
        return false;
    }
    m_editor->setFilePath(m_path);
    emit titleChanged();
    return true;
}

void ScriptDocument::setFilePath(const QString& path)
{
    m_path = path;
    m_editor->setFilePath(path);
    emit titleChanged();
}

bool ScriptDocument::isModified() const
{
    return m_editor->document()->isModified();
}

} // namespace lumen
