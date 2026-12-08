#include "ApiDatabase.h"

#include <QFile>
#include <QRegularExpression>

#include <algorithm>

namespace lumen {

namespace {

// Index of the bracket closing the one at `open`, or -1.
int matchingClose(const QString& s, int open)
{
    int depth = 0;
    for (int i = open; i < s.size(); ++i) {
        const QChar c = s[i];
        if (c == '(' || c == '{' || c == '[' || c == '<') ++depth;
        else if (c == ')' || c == '}' || c == ']' || c == '>') {
            if (s.mid(i - 1, 2) == "->")
                continue;   // the arrow, not a bracket
            if (--depth == 0)
                return i;
        }
    }
    return -1;
}

// "(a: number) -> string" -> params "a: number", returns "string".
bool splitFunctionType(const QString& type, QString* params, QString* returns)
{
    const QString t = type.trimmed();
    if (!t.startsWith('('))
        return false;
    const int close = matchingClose(t, 0);
    if (close < 0)
        return false;
    const QString rest = t.mid(close + 1).trimmed();
    if (!rest.startsWith("->"))
        return false;
    *params = t.mid(1, close - 1).trimmed();
    *returns = rest.mid(2).trimmed();
    return true;
}

QString readResource(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

} // namespace

// ------------------------------------------------------------------ ApiEntry

QString ApiEntry::signature() const
{
    const QString prefix = owner.isEmpty() ? QString() : owner + (kind == Method ? ":" : ".");
    switch (kind) {
    case Function:
    case Method: {
        QString s = prefix + name + "(" + params + ")";
        if (!returns.isEmpty() && returns != "()")
            s += " -> " + returns;
        return s;
    }
    case Property:
    case Field:
    case Variable:
        return type.isEmpty() ? prefix + name : prefix + name + ": " + type;
    case Library:  return name + " (library)";
    case Class:    return "class " + name;
    case Keyword:  return name;
    }
    return name;
}

QString ApiEntry::detail() const
{
    switch (kind) {
    case Function:
    case Method:
        return (returns.isEmpty() || returns == "()") ? "(" + params + ")"
                                                      : "(" + params + ") -> " + returns;
    case Library:  return "library";
    case Class:    return "class";
    case Keyword:  return "keyword";
    default:       return type;
    }
}

QString ApiEntry::valueType() const
{
    return isCallable() ? returns : type;
}

// --------------------------------------------------------------- ApiDatabase

const ApiDatabase& ApiDatabase::instance()
{
    static const ApiDatabase db;
    return db;
}

ApiDatabase::ApiDatabase()
{
    static const char* keywords[] = {
        "and", "break", "const", "continue", "do", "else", "elseif", "end", "export", "false", "for",
        "function", "if", "in", "local", "nil", "not", "or", "repeat", "return", "then",
        "true", "type", "until", "while",
    };
    for (const char* k : keywords) {
        ApiEntry e;
        e.name = QString::fromLatin1(k);
        e.kind = ApiEntry::Keyword;
        m_globals << e;
    }
    parse(readResource(":/api/stdlib.d.luau"));
    parse(readResource(":/api/lumen.d.luau"));

    // Libraries without docs yet still deserve a name in the list.
    for (const char* lib : {"bit32", "buffer", "utf8", "vector"}) {
        if (!global(lib)) {
            ApiEntry e;
            e.name = QString::fromLatin1(lib);
            e.kind = ApiEntry::Library;
            e.type = "@" + e.name;
            m_globals << e;
        }
    }
}

const ApiEntry* ApiDatabase::global(const QString& name) const
{
    for (const ApiEntry& e : m_globals)
        if (e.name == name)
            return &e;
    return nullptr;
}

const QList<ApiEntry>* ApiDatabase::members(const QString& typeName) const
{
    auto it = m_types.constFind(stripOptional(typeName));
    return it == m_types.constEnd() ? nullptr : &*it;
}

const ApiEntry* ApiDatabase::member(const QString& typeName, const QString& name) const
{
    if (const QList<ApiEntry>* list = members(typeName))
        for (const ApiEntry& e : *list)
            if (e.name == name)
                return &e;
    return nullptr;
}

void ApiDatabase::addMember(const QString& typeName, ApiEntry e)
{
    e.owner = typeName.startsWith('@') ? typeName.mid(1) : typeName;
    m_types[typeName] << e;
}

QString ApiDatabase::stripOptional(QString type)
{
    type = type.trimmed();
    while (type.endsWith('?'))
        type.chop(1);
    return type.trimmed();
}

QString ApiDatabase::firstOfTuple(QString type)
{
    type = type.trimmed();
    if (type.startsWith('(') && matchingClose(type, 0) == type.size() - 1) {
        const QStringList parts = splitTopLevel(type.mid(1, type.size() - 2));
        return parts.isEmpty() ? QString() : parts.first().trimmed();
    }
    return type;
}

QString ApiDatabase::elementType(QString type)
{
    type = stripOptional(type);
    if (!type.startsWith('{') || !type.endsWith('}'))
        return {};
    QString inner = type.mid(1, type.size() - 2).trimmed();
    static const QRegularExpression dict(R"(^\[[^\]]*\]\s*:\s*(.+)$)");   // { [string]: T }
    const auto m = dict.match(inner);
    return m.hasMatch() ? m.captured(1).trimmed() : inner;
}

QStringList ApiDatabase::splitTopLevel(const QString& s, QChar sep)
{
    QStringList out;
    int depth = 0, start = 0;
    for (int i = 0; i < s.size(); ++i) {
        const QChar c = s[i];
        if (c == '(' || c == '{' || c == '[' || c == '<') ++depth;
        else if ((c == ')' || c == '}' || c == ']' || c == '>') && s.mid(i - 1, 2) != "->") --depth;
        else if (c == sep && depth == 0) {
            out << s.mid(start, i - start).trimmed();
            start = i + 1;
        }
    }
    const QString last = s.mid(start).trimmed();
    if (!last.isEmpty() || !out.isEmpty())
        out << last;
    return out;
}

QString ApiDatabase::paramType(const QString& param)
{
    const int colon = int(param.indexOf(':'));
    return colon < 0 ? QString() : param.mid(colon + 1).trimmed();
}

// Line-based parser for the subset of luau-lsp definition syntax our files use:
//   --- doc                      (documents the next item)
//   type Name = { field: T, }    (record type)
//   declare extern type Name with ... end   (or the older `declare class Name`; properties and `function m(self, ...): R`)
//   declare name: { f: (..) -> R, p: T, }
//   declare function name(..): R
void ApiDatabase::parse(const QString& source)
{
    enum class Block { None, Class, Record, Library } block = Block::None;
    QString blockName;
    QString doc;

    static const QRegularExpression classRe(R"(^declare\s+(?:class|extern\s+type)\s+(\w+))");
    static const QRegularExpression recordRe(R"(^(?:export\s+)?type\s+(\w+)\s*=\s*\{\s*$)");
    static const QRegularExpression libraryRe(R"(^declare\s+(\w+)\s*:\s*\{\s*$)");
    static const QRegularExpression globalVarRe(R"(^declare\s+(\w+)\s*:\s*(.+)$)");
    static const QRegularExpression globalFnRe(R"(^declare\s+function\s+(\w+)\s*(\(.*)$)");
    static const QRegularExpression methodRe(R"(^function\s+(\w+)\s*(\(.*)$)");
    static const QRegularExpression fieldRe(R"(^(\w+)\s*:\s*(.+?),?$)");

    // "(self, a: T): R" -> params / returns
    auto parseFnTail = [](const QString& tail, QString* params, QString* returns) {
        const int close = matchingClose(tail, 0);
        if (close < 0)
            return false;
        *params = tail.mid(1, close - 1).trimmed();
        QString rest = tail.mid(close + 1).trimmed();
        *returns = rest.startsWith(':') ? rest.mid(1).trimmed() : QString("()");
        return true;
    };

    for (QString line : source.split('\n')) {
        line = line.trimmed();
        if (line.startsWith("---")) {
            const QString text = line.mid(3).trimmed();
            doc += doc.isEmpty() ? text : "\n" + text;
            continue;
        }
        if (line.isEmpty() || line.startsWith("--")) {
            if (line.isEmpty() && block == Block::None)
                doc.clear();
            continue;
        }

        ApiEntry e;
        e.doc = doc;
        doc.clear();

        switch (block) {
        case Block::None: {
            QRegularExpressionMatch m;
            if ((m = classRe.match(line)).hasMatch()) {
                block = Block::Class;
                blockName = m.captured(1);
                e.name = blockName;
                e.kind = ApiEntry::Class;
                m_types[blockName];   // known even if empty
                if (!global(blockName))   // a library with the same name wins (value namespace)
                    m_globals << e;
            } else if ((m = recordRe.match(line)).hasMatch()) {
                block = Block::Record;
                blockName = m.captured(1);
                m_types[blockName];
            } else if ((m = libraryRe.match(line)).hasMatch()) {
                block = Block::Library;
                e.name = m.captured(1);
                blockName = "@" + e.name;   // libraries live under "@name": "Color" can also be a class
                e.kind = ApiEntry::Library;
                e.type = blockName;
                m_types[blockName];
                m_globals.erase(std::remove_if(m_globals.begin(), m_globals.end(), [&](const ApiEntry& g) {
                    return g.name == e.name && g.kind == ApiEntry::Class;
                }), m_globals.end());
                m_globals << e;
            } else if ((m = globalFnRe.match(line)).hasMatch()) {
                e.name = m.captured(1);
                e.kind = ApiEntry::Function;
                if (parseFnTail(m.captured(2), &e.params, &e.returns))
                    m_globals << e;
            } else if ((m = globalVarRe.match(line)).hasMatch()) {
                e.name = m.captured(1);
                e.kind = ApiEntry::Variable;
                e.type = m.captured(2).trimmed();
                m_globals << e;
            }
            break;
        }
        case Block::Class:
            if (line == "end") {
                block = Block::None;
            } else if (auto m = methodRe.match(line); m.hasMatch()) {
                e.name = m.captured(1);
                e.kind = ApiEntry::Method;
                if (parseFnTail(m.captured(2), &e.params, &e.returns)) {
                    static const QRegularExpression selfRe(R"(^self\s*(:\s*\w+)?\s*,?\s*)");
                    e.params.remove(selfRe);
                    addMember(blockName, e);
                }
            } else if (auto f = fieldRe.match(line); f.hasMatch()) {
                e.name = f.captured(1);
                e.kind = ApiEntry::Property;
                e.type = f.captured(2).trimmed();
                addMember(blockName, e);
            }
            break;
        case Block::Record:
        case Block::Library:
            if (line.startsWith('}')) {
                block = Block::None;
            } else if (auto f = fieldRe.match(line); f.hasMatch()) {
                e.name = f.captured(1);
                const QString type = f.captured(2).trimmed();
                if (block == Block::Library && splitFunctionType(type, &e.params, &e.returns)) {
                    e.kind = ApiEntry::Function;
                } else {
                    e.kind = block == Block::Record ? ApiEntry::Field : ApiEntry::Property;
                    e.type = type;
                }
                addMember(blockName, e);
            }
            break;
        }
    }
}

} // namespace lumen
