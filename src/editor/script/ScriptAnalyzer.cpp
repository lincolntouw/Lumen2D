#include "ScriptAnalyzer.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

namespace lumen {

namespace {

bool isIdentChar(QChar c) { return c.isLetterOrNumber() || c == '_'; }
bool isIdentStart(QChar c) { return c.isLetter() || c == '_'; }
bool isOpen(QChar c) { return c == '(' || c == '[' || c == '{'; }
bool isClose(QChar c) { return c == ')' || c == ']' || c == '}'; }

int matchForward(const QString& s, int open)
{
    int depth = 0;
    for (int i = open; i < s.size(); ++i) {
        if (isOpen(s[i])) ++depth;
        else if (isClose(s[i]) && --depth == 0) return i;
    }
    return -1;
}

int matchBackward(const QString& s, int close)
{
    int depth = 0;
    for (int i = close; i >= 0; --i) {
        if (isClose(s[i])) ++depth;
        else if (isOpen(s[i]) && --depth == 0) return i;
    }
    return -1;
}

// The comment lines directly above position `pos` ("--- jumps" / "-- jumps").
QString docAbove(const QString& text, int pos)
{
    QStringList lines;
    int end = int(text.lastIndexOf('\n', pos - 1));
    while (end > 0) {
        const int start = int(text.lastIndexOf('\n', end - 1)) + 1;
        const QString line = text.mid(start, end - start).trimmed();
        if (!line.startsWith("--") || line.startsWith("--[["))
            break;
        QString body = line.mid(2);
        while (body.startsWith('-'))
            body.remove(0, 1);
        lines.prepend(body.trimmed());
        end = start - 1;
    }
    return lines.join('\n').trimmed();
}

// Type of a literal, or "" if `expr` isn't one.
QString literalType(const QString& expr)
{
    if (expr.isEmpty()) return {};
    const QChar c = expr[0];
    if (c == '"' || c == '\'' || c == '`' || expr.startsWith("[[")) return "string";
    if (c.isDigit() || (c == '-' && expr.size() > 1 && expr[1].isDigit())) return "number";
    if (expr == "true" || expr == "false") return "boolean";
    if (expr.startsWith("function")) return "function";
    return {};
}

ApiEntry makeFunction(const QString& owner, const QString& name, bool method, const QString& params,
                      const QString& returns, const QString& doc)
{
    ApiEntry e;
    e.name = name;
    e.owner = owner;
    e.kind = method ? ApiEntry::Method : ApiEntry::Function;
    e.params = params.trimmed();
    e.returns = returns.trimmed();
    e.doc = doc;
    return e;
}

void addUnique(QList<ApiEntry>& list, const ApiEntry& e)
{
    for (const ApiEntry& x : list)
        if (x.name == e.name)
            return;
    list << e;
}

const QSet<QString>& keywordSet()
{
    static const QSet<QString> set = [] {
        QSet<QString> s;
        for (const ApiEntry& e : ApiDatabase::instance().globals())
            if (e.kind == ApiEntry::Keyword)
                s.insert(e.name);
        return s;
    }();
    return set;
}

} // namespace

ScriptAnalyzer::ScriptAnalyzer(const QString& text, const QString& filePath)
    : m_filePath(filePath)
{
    scan(text);
}

// ------------------------------------------------------------------ scanning

void ScriptAnalyzer::scan(const QString& text)
{
    using RE = QRegularExpression;
    const auto ML = RE::MultilineOption;

    // Plain identifiers, for word completion.
    static const RE wordRe(R"(\b[A-Za-z_]\w{2,}\b)");
    for (auto it = wordRe.globalMatch(text); it.hasNext();)
        m_words.insert(it.next().captured());

    // function foo(a, b): R    local function foo(...)    function M.foo / M:foo
    static const RE fnRe(R"(^[ \t]*(?:(?:local|const)[ \t]+)?function[ \t]+([A-Za-z_][\w.:]*)[ \t]*\(([^)\n]*)\)(?:[ \t]*:[ \t]*([^\n]+?))?[ \t]*$)", ML);
    for (auto it = fnRe.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        const QString full = m.captured(1);
        const int sep = int(std::max(full.lastIndexOf('.'), full.lastIndexOf(':')));
        const QString doc = docAbove(text, int(m.capturedStart()));
        if (sep < 0) {
            m_functions.insert(full, makeFunction({}, full, false, m.captured(2), m.captured(3), doc));
        } else {
            const QString owner = full.left(sep);
            if (!owner.contains('.') && !owner.contains(':'))
                addUnique(m_localTypes["local:" + owner],
                          makeFunction(owner, full.mid(sep + 1), full[sep] == ':', m.captured(2),
                                       m.captured(3), doc));
        }
    }

    // Parameter annotations: function(e: Entity, dt: number)
    static const RE paramsRe(R"(\bfunction\b[^(\n]*\(([^)\n]*)\))");
    static const RE paramRe(R"(^\s*(\w+)\s*:\s*(.+?)\s*$)");
    for (auto it = paramsRe.globalMatch(text); it.hasNext();) {
        for (const QString& p : ApiDatabase::splitTopLevel(it.next().captured(1))) {
            const auto m = paramRe.match(p);
            if (m.hasMatch())
                m_varTypes.insert(m.captured(1), m.captured(2));
        }
    }

    // local x: T = ...
    static const RE annotRe(R"(\b(?:local|const)[ \t]+(\w+)[ \t]*:[ \t]*([^=\n]+?)[ \t]*(?:=|$))", ML);
    for (auto it = annotRe.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        m_varTypes.insert(m.captured(1), m.captured(2).trimmed());
    }

    // local x = expr    /   x = expr (globals)
    static const RE requireRe(R"(^require\s*\(\s*["']([^"']+)["']\s*\))");
    static const RE localRe(R"(\b(?:local|const)[ \t]+(\w+)[ \t]*=[ \t]*([^\n]+))");
    static const RE globalRe(R"(^[ \t]*([A-Za-z_]\w*)[ \t]*=[ \t]*([^=\n][^\n]*))", ML);
    auto takeAssignment = [&](const RE& re, bool overwrite) {
        for (auto it = re.globalMatch(text); it.hasNext();) {
            const auto m = it.next();
            const QString name = m.captured(1);
            QString expr = m.captured(2);
            const int comment = int(expr.indexOf("--"));
            if (comment >= 0)
                expr = expr.left(comment);
            expr = expr.trimmed();
            if (m_varTypes.contains(name) || (!overwrite && m_varExprs.contains(name)))
                continue;
            if (const auto r = requireRe.match(expr); r.hasMatch()) {
                scanRequire(name, r.captured(1));
                continue;
            }
            m_varExprs.insert(name, expr);
            if (expr.startsWith('{')) {   // local cfg = { speed = 200, jump = function() end }
                scanTableMembers(text, name, "local:" + name);
            }
        }
    };
    takeAssignment(localRe, true);
    takeAssignment(globalRe, false);

    // for k, v in ipairs(expr) / pairs(expr) / expr do
    static const RE forRe(R"(\bfor[ \t]+(\w+)[ \t]*,[ \t]*(\w+)[ \t]+in[ \t]+(.+?)[ \t]+do\b)");
    static const RE wrapRe(R"(^(i?pairs)\s*\((.*)\)$)");
    for (auto it = forRe.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        QString expr = m.captured(3).trimmed();
        bool numericKeys = false;
        if (const auto w = wrapRe.match(expr); w.hasMatch()) {
            numericKeys = w.captured(1) == "ipairs";
            expr = w.captured(2).trimmed();
        }
        if (numericKeys)
            m_varTypes.insert(m.captured(1), "number");
        m_varExprs.insert(m.captured(2), "__elem:" + expr);
        m_varTypes.remove(m.captured(2));
    }

    // Tables built up member by member: M.speed = 3 / function M.jump() (above)
    static const RE fieldAssignRe(R"(^[ \t]*([A-Za-z_]\w*)\.(\w+)[ \t]*=[ \t]*([^=\n][^\n]*))", ML);
    static const RE fnValueRe(R"(^function\s*\(([^)]*)\))");
    for (auto it = fieldAssignRe.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        ApiEntry e;
        e.name = m.captured(2);
        e.owner = m.captured(1);
        const QString value = m.captured(3).trimmed();
        if (const auto f = fnValueRe.match(value); f.hasMatch()) {
            e = makeFunction(e.owner, e.name, false, f.captured(1), {}, docAbove(text, int(m.capturedStart())));
        } else {
            e.kind = ApiEntry::Property;
            e.type = literalType(value);
        }
        addUnique(m_localTypes["local:" + m.captured(1)], e);
    }
}

// Members of a table constructor `name = { a = 1, f = function(x) end }`.
void ScriptAnalyzer::scanTableMembers(const QString& text, const QString& tableName, const QString& typeName)
{
    const QRegularExpression ctorRe(tableName.isEmpty()
        ? QStringLiteral(R"(^return\s*\{)")
        : QStringLiteral(R"(\b%1[ \t]*=[ \t]*\{)").arg(QRegularExpression::escape(tableName)),
        QRegularExpression::MultilineOption);
    const auto m = ctorRe.match(text);
    if (!m.hasMatch())
        return;
    const int open = int(m.capturedEnd()) - 1;
    const int close = matchForward(text, open);
    if (close < 0)
        return;

    static const QRegularExpression entryRe(R"(^\s*(\w+)\s*=\s*(.*)$)",
                                            QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression fnValueRe(R"(^function\s*\(([^)]*)\))");
    QList<ApiEntry>& list = m_localTypes[typeName];
    for (QString part : ApiDatabase::splitTopLevel(text.mid(open + 1, close - open - 1).replace(';', ','))) {
        const auto e = entryRe.match(part);
        if (!e.hasMatch())
            continue;
        const QString value = e.captured(2).trimmed();
        ApiEntry entry;
        if (const auto f = fnValueRe.match(value); f.hasMatch()) {
            entry = makeFunction(tableName, e.captured(1), false, f.captured(1), {}, {});
        } else {
            entry.name = e.captured(1);
            entry.owner = tableName;
            entry.kind = ApiEntry::Property;
            entry.type = literalType(value);
        }
        addUnique(list, entry);
    }
}

// local utils = require("scripts/utils"): what does that module return?
void ScriptAnalyzer::scanRequire(const QString& var, const QString& module)
{
    // Project folder = nearest parent with project.lumen.
    QDir dir = QFileInfo(m_filePath).absoluteDir();
    if (m_filePath.isEmpty())
        return;
    for (QDir d = dir; ; ) {
        if (QFileInfo::exists(d.filePath("project.lumen"))) { dir = d; break; }
        if (!d.cdUp()) break;
    }
    QString path;
    for (const QString& candidate : {module, module + ".luau", module + ".lua"}) {
        const QFileInfo fi(dir.filePath(candidate));
        if (fi.isFile()) { path = fi.canonicalFilePath(); break; }
    }
    if (path.isEmpty())
        return;

    // Cache by path + modification time; modules are re-read when they change.
    struct Cached { QDateTime modified; QList<ApiEntry> members; };
    static QHash<QString, Cached> cache;
    const QString type = "module:" + path;
    const QDateTime modified = QFileInfo(path).lastModified();
    auto it = cache.constFind(path);
    if (it == cache.constEnd() || it->modified != modified) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly))
            return;
        const QString source = QString::fromUtf8(f.readAll());

        // "return M" at the start of a line: M's members. "return { ... }": the constructor.
        static const QRegularExpression returnRe(R"(^return[ \t]+(\w+)[ \t]*;?[ \t]*$)",
                                                 QRegularExpression::MultilineOption);
        QString returned;
        for (auto r = returnRe.globalMatch(source); r.hasNext();)
            returned = r.next().captured(1);

        ScriptAnalyzer sub(source);
        if (returned.isEmpty())
            sub.scanTableMembers(source, {}, "module");
        QList<ApiEntry> members = returned.isEmpty() ? sub.m_localTypes.value("module")
                                                     : sub.m_localTypes.value("local:" + returned);
        for (ApiEntry& e : members)
            e.owner = var;
        it = cache.insert(path, {modified, members});
    }
    QList<ApiEntry> members = it->members;
    for (ApiEntry& e : members)
        e.owner = var;
    m_localTypes.insert(type, members);
    m_varTypes.insert(var, type);
}

// ----------------------------------------------------------------- queries

QString ScriptAnalyzer::variableType(const QString& name) const
{
    if (auto it = m_varTypes.constFind(name); it != m_varTypes.constEnd())
        return ApiDatabase::stripOptional(*it);

    QString type;
    if (auto it = m_varExprs.constFind(name); it != m_varExprs.constEnd() && !m_resolving.contains(name)) {
        m_resolving.insert(name);
        if (it->startsWith("__elem:")) {
            // `for _, v in expr`: v is an element of expr, i.e. the type of expr[1].
            type = typeOf(it->mid(7) + "[1]");
        } else {
            type = typeOf(*it);
        }
        m_resolving.remove(name);
    }
    if (type.isEmpty() && m_localTypes.contains("local:" + name))
        type = "local:" + name;
    return type;
}

const ApiEntry* ScriptAnalyzer::function(const QString& name) const
{
    auto it = m_functions.constFind(name);
    return it == m_functions.constEnd() ? nullptr : &*it;
}

QString ScriptAnalyzer::typeOf(const QString& expression) const
{
    const QString t = expression.trimmed();
    if (t.isEmpty())
        return {};
    if (const QString lit = literalType(t); !lit.isEmpty())
        return lit;
    if (!isIdentStart(t[0]))
        return {};

    const ApiDatabase& db = ApiDatabase::instance();
    int i = 0;
    while (i < t.size() && isIdentChar(t[i]))
        ++i;
    const QString base = t.left(i);

    QString type;              // type of the value so far (unstripped)
    ApiEntry callable;         // set when the value so far is a function
    bool isCallable = false;

    type = variableType(base);
    if (type.isEmpty()) {
        if (const ApiEntry* f = function(base)) {
            callable = *f;
            isCallable = true;
        } else if (const ApiEntry* g = db.global(base)) {
            if (g->isCallable()) { callable = *g; isCallable = true; }
            else if (g->kind == ApiEntry::Class) type = g->name;
            else type = g->type;
        }
    }

    while (i < t.size()) {
        const QChar c = t[i];
        if (c.isSpace()) {
            ++i;
        } else if (c == '(') {
            const int close = matchForward(t, i);
            if (close < 0) return {};
            type = isCallable ? ApiDatabase::firstOfTuple(callable.returns) : QString();
            isCallable = false;
            i = close + 1;
        } else if (c == '.' || c == ':') {
            int j = ++i;
            while (i < t.size() && isIdentChar(t[i]))
                ++i;
            const ApiEntry* m = isCallable ? nullptr : memberOf(type, t.mid(j, i - j));
            if (!m) return {};
            if (m->isCallable()) { callable = *m; isCallable = true; type.clear(); }
            else type = m->type;
        } else if (c == '[') {
            const int close = matchForward(t, i);
            if (close < 0) return {};
            type = ApiDatabase::elementType(type);
            i = close + 1;
        } else {
            return {};   // operators etc.: too clever for us
        }
    }
    if (isCallable)
        return "function";
    return ApiDatabase::stripOptional(ApiDatabase::firstOfTuple(type));
}

QList<ApiEntry> ScriptAnalyzer::membersOf(const QString& type) const
{
    if (type.startsWith("local:") || type.startsWith("module:"))
        return m_localTypes.value(type);
    if (const QList<ApiEntry>* list = ApiDatabase::instance().members(type))
        return *list;
    return {};
}

const ApiEntry* ScriptAnalyzer::memberOf(const QString& type, const QString& name) const
{
    if (type.startsWith("local:") || type.startsWith("module:")) {
        auto it = m_localTypes.constFind(type);
        if (it != m_localTypes.constEnd())
            for (const ApiEntry& e : *it)
                if (e.name == name)
                    return &e;
        return nullptr;
    }
    return ApiDatabase::instance().member(type, name);
}

QList<ApiEntry> ScriptAnalyzer::memberCompletions(const QString& expression, bool colon) const
{
    const QString type = typeOf(expression);
    QList<ApiEntry> list;

    if (type == "string") {
        // s:upper() - string library functions, called as methods.
        for (ApiEntry e : membersOf("@string")) {
            if (!e.isCallable()) continue;
            QStringList params = ApiDatabase::splitTopLevel(e.params);
            if (!params.isEmpty()) params.removeFirst();
            e.params = params.join(", ");
            e.kind = ApiEntry::Method;
            e.owner = "string";
            list << e;
        }
        return colon ? list : QList<ApiEntry>{};
    }

    list = membersOf(type);
    if (list.isEmpty() && type.isEmpty() && !isIdentStart(expression.isEmpty() ? QChar() : expression[0]))
        return {};
    if (list.isEmpty() && type.isEmpty()) {
        // Unknown variable: whatever the script already uses after "expr.",
        // or Entity members (most unknowns in game code are entities).
        const QString base = expression.trimmed();
        if (!m_localTypes.contains("local:" + base))
            list = membersOf("Entity");
    }
    if (colon) {
        QList<ApiEntry> methods;
        for (const ApiEntry& e : list)
            if (e.isCallable())
                methods << e;
        return methods;
    }
    return list;
}

QList<ApiEntry> ScriptAnalyzer::globalCompletions() const
{
    QList<ApiEntry> out = ApiDatabase::instance().globals();
    QSet<QString> seen;
    for (const ApiEntry& e : out)
        seen.insert(e.name);

    for (const ApiEntry& f : m_functions)
        if (!seen.contains(f.name)) { out << f; seen.insert(f.name); }

    auto addVar = [&](const QString& name) {
        if (seen.contains(name) || keywordSet().contains(name))
            return;
        ApiEntry e;
        e.name = name;
        e.kind = ApiEntry::Variable;
        const QString t = variableType(name);
        e.type = t.startsWith("local:") || t.startsWith("module:") ? QString("table") : t;
        out << e;
        seen.insert(name);
    };
    for (auto it = m_varTypes.constBegin(); it != m_varTypes.constEnd(); ++it) addVar(it.key());
    for (auto it = m_varExprs.constBegin(); it != m_varExprs.constEnd(); ++it) addVar(it.key());
    for (const QString& w : m_words) addVar(w);
    return out;
}

bool ScriptAnalyzer::describe(const QString& ownerExpression, const QString& name, ApiEntry* out) const
{
    if (!ownerExpression.isEmpty()) {
        const QString type = typeOf(ownerExpression);
        if (const ApiEntry* m = memberOf(type, name)) {
            *out = *m;
            if (type.startsWith("local:") || type.startsWith("module:"))
                out->owner = ownerExpression;
            return true;
        }
        return false;
    }
    if (m_varTypes.contains(name) || m_varExprs.contains(name)) {
        ApiEntry e;
        e.name = name;
        e.kind = ApiEntry::Variable;
        const QString t = variableType(name);
        e.type = t.startsWith("local:") || t.startsWith("module:") ? QString("table") : t;
        *out = e;
        return true;
    }
    if (const ApiEntry* f = function(name)) { *out = *f; return true; }
    if (const ApiEntry* g = ApiDatabase::instance().global(name); g && g->kind != ApiEntry::Keyword) {
        *out = *g;
        return true;
    }
    return false;
}

QString ScriptAnalyzer::expressionBefore(const QString& textBefore)
{
    const QString& t = textBefore;
    int i = int(t.size());
    while (i > 0) {
        const QChar c = t[i - 1];
        if (c == ')' || c == ']') {
            const int open = matchBackward(t, i - 1);
            if (open < 0) break;
            i = open;
            continue;   // a call/index must follow a name
        }
        if (!isIdentChar(c))
            break;
        while (i > 0 && isIdentChar(t[i - 1]))
            --i;
        if (i > 1 && (t[i - 1] == '.' || t[i - 1] == ':')
            && (isIdentChar(t[i - 2]) || t[i - 2] == ')' || t[i - 2] == ']')) {
            --i;
            continue;
        }
        break;
    }
    const QString expr = t.mid(i);
    return (!expr.isEmpty() && isIdentStart(expr[0])) ? expr : QString();
}

ScriptAnalyzer::Call ScriptAnalyzer::callAt(const QString& textBeforeCursor) const
{
    Call call;
    const QString& t = textBeforeCursor;
    const int stop = std::max(0, int(t.size()) - 2000);

    int depth = 0, commas = 0;
    int firstComma = -1;          // nearest top-level comma (for the table key check)
    int tableOpen = -1;
    QString tableSegment;
    for (int i = int(t.size()) - 1; i >= stop; --i) {
        const QChar c = t[i];
        if (isClose(c)) { ++depth; continue; }
        if (!isOpen(c)) {
            if (c == ',' && depth == 0) {
                ++commas;
                if (firstComma < 0) firstComma = i;
            }
            continue;
        }
        if (depth > 0) { --depth; continue; }

        // An unmatched opener.
        if (c == '{' && tableOpen < 0) {
            tableOpen = i;
            const int segStart = firstComma >= 0 ? firstComma + 1 : i + 1;
            tableSegment = t.mid(segStart);
            commas = 0;
            firstComma = -1;
            continue;
        }
        if (c != '(')
            return call;

        // Inside a function body (`task.spawn(function() ...`)? Then it's not this call.
        static const QRegularExpression bodyRe(R"(\b(function|do|then|end|repeat)\b)");
        const QString inside = t.mid(i + 1);
        if (bodyRe.match(tableOpen >= 0 ? t.mid(i + 1, tableOpen - i - 1) : inside).hasMatch())
            return call;
        if (tableOpen >= 0 && bodyRe.match(tableSegment).hasMatch())
            return call;

        QString callee = t.left(i);
        while (!callee.isEmpty() && callee.back().isSpace())
            callee.chop(1);
        callee = expressionBefore(callee);
        if (callee.isEmpty())
            return call;

        // Split "owner.name" / "owner:name".
        int sep = -1;
        for (int k = int(callee.size()) - 1; k >= 0; --k) {
            if (!isIdentChar(callee[k])) {
                if (callee[k] == '.' || callee[k] == ':') sep = k;
                break;
            }
        }
        ApiEntry fn;
        if (sep >= 0) {
            ApiEntry e;
            if (!describe(callee.left(sep), callee.mid(sep + 1), &e) || !e.isCallable())
                return call;
            fn = e;
        } else if (const ApiEntry* f = function(callee)) {
            fn = *f;
        } else if (const ApiEntry* g = ApiDatabase::instance().global(callee); g && g->isCallable()) {
            fn = *g;
        } else {
            return call;
        }

        call.valid = true;
        call.function = fn;
        call.argIndex = commas;
        if (tableOpen >= 0) {
            static const QRegularExpression keyRe(R"(^\s*[A-Za-z_]?\w*$)");
            const QStringList params = ApiDatabase::splitTopLevel(fn.params);
            if (commas < params.size()) {
                const QString type = ApiDatabase::stripOptional(ApiDatabase::paramType(params[commas]));
                if (!membersOf(type).isEmpty()) {
                    call.tableType = type;
                    call.atTableKey = keyRe.match(tableSegment).hasMatch();
                }
            }
        }
        return call;
    }
    return call;
}

} // namespace lumen
