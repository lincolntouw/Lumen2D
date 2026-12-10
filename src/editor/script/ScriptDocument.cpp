#include "ScriptDocument.h"

#include "CodeEditor.h"
#include "FindBar.h"
#include "LuauHighlighter.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QSaveFile>
#include <QVBoxLayout>

namespace lumen {

bool ScriptDocument::isGeneratedTypesFile(const QString& path)
{
    const QFileInfo info(path);
    if (info.fileName().compare("lumen.d.luau", Qt::CaseInsensitive) != 0)
        return false;
    QDir dir = info.dir();
    if (dir.dirName().compare("types", Qt::CaseInsensitive) != 0 || !dir.cdUp())
        return false;
    return dir.exists("project.lumen");
}

ScriptDocument::ScriptDocument(const QString& filePath, QWidget* parent)
    : EditorDocument(parent)
    , m_path(filePath)
    , m_editor(new CodeEditor)
    , m_findBar(new FindBar(m_editor))
    , m_banner(new QLabel)
{
    m_banner->setObjectName("DimLabel");
    m_banner->setWordWrap(true);
    m_banner->setContentsMargins(8, 4, 8, 4);
    m_banner->setText("Read-only: Studio writes this file (the Lumen2D API types for VS Code + luau-lsp) "
                      "and updates it when the project opens. Studio itself doesn't need it.");

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_banner);
    layout->addWidget(m_editor);
    layout->addWidget(m_findBar);
    m_editor->setFilePath(filePath);
    applyFileType();

    connect(m_editor->document(), &QTextDocument::modificationChanged, this, &ScriptDocument::titleChanged);
}

void ScriptDocument::applyFileType()
{
    const QString name = QFileInfo(m_path).fileName().toLower();
    const bool luau = name.endsWith(".luau") || name.endsWith(".lua");   // .d.luau too: colours help there
    if (luau && !m_highlighter) {
        m_highlighter = new LuauHighlighter(m_editor->document());
    } else if (!luau && m_highlighter) {
        delete m_highlighter;
        m_highlighter = nullptr;
    }
    const bool generated = isGeneratedTypesFile(m_path);
    m_editor->setReadOnly(generated);
    m_banner->setVisible(generated);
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
    applyFileType();
    emit titleChanged();
    return true;
}

void ScriptDocument::setFilePath(const QString& path)
{
    m_path = path;
    m_editor->setFilePath(path);
    applyFileType();
    emit titleChanged();
}

bool ScriptDocument::isModified() const
{
    return m_editor->document()->isModified();
}

} // namespace lumen
