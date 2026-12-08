#pragma once
// ApiDatabase: everything autocomplete and hover docs know about the API.
//
// Built at startup by parsing two definition files compiled into the editor:
//   resources/api/lumen.d.luau   - the Lumen2D API (also copied into projects)
//   resources/api/stdlib.d.luau  - Luau built-ins (editor only)
// So to document a new binding, edit lumen.d.luau - no C++ needed.
//
// "Types" are looked up by name: a class ("Entity"), a record type
// ("EntityProps") or a library, stored as "@" + its global ("@world"), so a
// name like "Color" can be both a class and a library.

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

namespace lumen {

struct ApiEntry
{
    enum Kind { Function, Method, Property, Library, Class, Keyword, Variable, Field };

    QString name;
    Kind kind = Variable;
    QString params;    // functions: "x: number, y: number"
    QString returns;   // functions: "Entity?" / "(number, number)"; else empty
    QString type;      // properties/variables/libraries: their type
    QString doc;
    QString owner;     // "world" for world.spawn, "" for globals

    // "world.spawn(props: EntityProps?) -> Entity", "Entity.x: number", ...
    QString signature() const;
    // Short text shown at the right of the suggestion list.
    QString detail() const;
    // The type of the value this produces: return type for functions, else `type`.
    QString valueType() const;
    bool isCallable() const { return kind == Function || kind == Method; }
};

class ApiDatabase
{
public:
    static const ApiDatabase& instance();

    const QList<ApiEntry>& globals() const { return m_globals; }
    const ApiEntry* global(const QString& name) const;

    // Members of a type, or nullptr if the type is unknown.
    const QList<ApiEntry>* members(const QString& typeName) const;
    const ApiEntry* member(const QString& typeName, const QString& name) const;

    // Type helpers (all tolerate surrounding spaces).
    static QString stripOptional(QString type);        // "Entity?" -> "Entity"
    static QString firstOfTuple(QString type);         // "(number, number)" -> "number"
    static QString elementType(QString type);          // "{ Entity }" -> "Entity"
    static QStringList splitTopLevel(const QString& s, QChar sep = ','); // respects () {} <>
    static QString paramType(const QString& param);    // "props: EntityProps?" -> "EntityProps?"

    // Parses a definition file; public so it can be reused for project files.
    void parse(const QString& source);

private:
    ApiDatabase();
    void addMember(const QString& typeName, ApiEntry e);

    QList<ApiEntry> m_globals;
    QHash<QString, QList<ApiEntry>> m_types;
};

} // namespace lumen
