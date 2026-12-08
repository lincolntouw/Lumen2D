#pragma once
// TypeChecker: real Luau type checking and linting for the script editor,
// powered by Luau.Analysis (the same checker luau-lsp and Roblox Studio use).
//
//   auto diags = TypeChecker::instance().check(filePath, editorText);
//
// - Knows the Lumen2D API from resources/api/lumen.d.luau.
// - Follows require("scripts/x") between project scripts. Unsaved text in
//   other open editors is used instead of the file on disk (setOverride).
// - The mode comes from EditorSettings::typeCheckMode (default: nonstrict).
//   A script can pick its own with a first-line comment:
//   --!strict, --!nonstrict or --!nocheck.
//
// Everything runs on the GUI thread; checks of typical scripts take a few
// milliseconds, and results are cached per module until it changes.

#include <QHash>
#include <QString>
#include <QVector>

#include <memory>

namespace lumen {

struct Diagnostic
{
    enum Severity { Error, Warning };
    Severity severity = Error;
    int line = 0, column = 0;          // 0-based, in QString characters
    int endLine = 0, endColumn = 0;
    QString message;
    QString code;                      // lint name, e.g. "LocalUnused"; empty for type errors
};

class TypeChecker
{
public:
    static TypeChecker& instance();
    ~TypeChecker();

    void setProjectRoot(const QString& root);

    // Type-checks `text` as the contents of `filePath`. Never throws.
    QVector<Diagnostic> check(const QString& filePath, const QString& text);

    // Text of a file that's open (and maybe unsaved) in an editor.
    void setOverride(const QString& filePath, const QString& text);
    void clearOverride(const QString& filePath);

    // Drops all cached results (after the mode setting changes).
    void reset();

    // Problems loading lumen.d.luau (for debugging the definitions file).
    QString definitionErrors() const { return m_definitionErrors; }

    struct Impl;

private:
    TypeChecker();
    QString moduleName(const QString& filePath) const;
    void ensureFrontend();

    std::unique_ptr<Impl> d;
    QString m_root;
    QString m_definitionErrors;
};

} // namespace lumen
