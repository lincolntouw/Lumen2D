#pragma once
// ScriptAnalyzer: a quick, forgiving look at one script, so autocomplete and
// hover docs know what a variable is. Not a real type checker - just patterns:
//
//   local p = world.spawn({...})        p: Entity       (return type)
//   local e: Entity = ...               e: Entity       (annotation)
//   for _, e in world.all() do          e: Entity       (element of {Entity})
//   function hit(e: Entity) ... end     e: Entity       (parameter annotation)
//   local M = {}  function M.foo(a)     M has member foo(a)
//   local utils = require("scripts/utils")   members of the table utils returns
//   local function jump(height) ...     call tips for your own functions
//
// Create one per request (it's cheap); it reads the text once.

#include "ApiDatabase.h"

#include <QHash>
#include <QSet>
#include <QString>

namespace lumen {

class ScriptAnalyzer
{
public:
    // `filePath` (optional) is used to find the project folder for require().
    ScriptAnalyzer(const QString& text, const QString& filePath = {});

    // Type of an expression like "player", "world.find('x')", "enemies[1]".
    // Returns "" if unknown. Optional markers ("?") are stripped.
    QString typeOf(const QString& expression) const;

    // Members of a type: API types or tables found in the script / modules.
    QList<ApiEntry> membersOf(const QString& type) const;
    const ApiEntry* memberOf(const QString& type, const QString& name) const;

    // Suggestions after "expr." (or "expr:" when `colon`).
    QList<ApiEntry> memberCompletions(const QString& expression, bool colon) const;
    // Suggestions for a bare identifier: keywords, globals, locals, functions.
    QList<ApiEntry> globalCompletions() const;

    // What a name refers to (for hover): API global, local function or variable.
    // `ownerExpression` is the part before "." / ":" if any.
    bool describe(const QString& ownerExpression, const QString& name, ApiEntry* out) const;

    // The function call the cursor is inside, for call tips.
    struct Call
    {
        bool valid = false;
        ApiEntry function;
        int argIndex = 0;          // 0-based parameter under the cursor
        bool atTableKey = false;   // cursor at a key inside `fn({ ... })`
        QString tableType;         // that table's type (e.g. "EntityProps")
    };
    Call callAt(const QString& textBeforeCursor) const;

    // The expression that ends at the end of `textBefore`, e.g. for
    // "local x = world.find('a')" -> "world.find('a')". Empty if none.
    static QString expressionBefore(const QString& textBefore);

private:
    void scan(const QString& text);
    void scanTableMembers(const QString& text, const QString& tableName, const QString& typeName);
    void scanRequire(const QString& var, const QString& module);
    QString variableType(const QString& name) const;
    const ApiEntry* function(const QString& name) const;

    QString m_filePath;
    QHash<QString, QString> m_varTypes;      // resolved
    QHash<QString, QString> m_varExprs;      // name -> expression, resolved on demand
    QHash<QString, QList<ApiEntry>> m_localTypes;   // "local:M", "module:<path>"
    QHash<QString, ApiEntry> m_functions;    // local / global functions defined in the script
    QSet<QString> m_words;                   // every identifier, for plain word completion
    mutable QSet<QString> m_resolving;       // recursion guard for m_varExprs
};

} // namespace lumen
