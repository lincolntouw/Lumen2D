#pragma once
// ScriptDocument: one open text file in a center tab = CodeEditor + FindBar,
// plus loading/saving. Luau files get syntax highlighting.

#include "EditorDocument.h"

namespace lumen {

class CodeEditor;
class FindBar;

class ScriptDocument : public EditorDocument
{
    Q_OBJECT
public:
    explicit ScriptDocument(const QString& filePath, QWidget* parent = nullptr);

    bool load(QString* error = nullptr) override;
    bool save(QString* error = nullptr) override;
    bool saveAs(const QString& newPath, QString* error = nullptr) override;
    QString saveFilter() const override { return "Luau scripts (*.luau *.lua);;All files (*)"; }

    QString filePath() const override { return m_path; }
    void setFilePath(const QString& path) override;
    bool isModified() const override;

    CodeEditor* editor() const { return m_editor; }
    FindBar* findBar() const { return m_findBar; }

private:
    QString m_path;
    CodeEditor* m_editor;
    FindBar* m_findBar;
};

} // namespace lumen