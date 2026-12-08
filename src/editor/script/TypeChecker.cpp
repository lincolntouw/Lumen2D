#include "TypeChecker.h"

#include "EditorSettings.h"

#include "Luau/BuiltinDefinitions.h"
#include "Luau/Config.h"
#include "Luau/Error.h"
#include "Luau/FileResolver.h"
#include "Luau/Frontend.h"
#include "Luau/LinterConfig.h"
#include "Luau/TypeArena.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <exception>
#include <unordered_map>

namespace lumen {
namespace {

std::string toStd(const QString& s) { return s.toStdString(); }
QString fromStd(const std::string& s) { return QString::fromStdString(s); }

QString readFile(const QString& path, bool* ok)
{
    QFile f(path);
    *ok = f.open(QIODevice::ReadOnly);
    if (!*ok)
        return {};
    QByteArray data = f.readAll();
    if (data.startsWith("\xEF\xBB\xBF"))
        data.remove(0, 3);
    return QString::fromUtf8(data);
}

// Converts a Luau position (0-based line, column in UTF-8 bytes) to a column
// in QString characters, so non-ASCII text lines up.
int charColumn(const QList<QByteArray>& lines, unsigned line, unsigned byteColumn)
{
    if (line >= unsigned(lines.size()))
        return int(byteColumn);
    const QByteArray& l = lines[int(line)];
    return int(QString::fromUtf8(l.left(int(qMin<qsizetype>(byteColumn, l.size())))).size());
}

} // namespace

// --------------------------------------------------------------- resolvers

struct TypeChecker::Impl : Luau::FileResolver, Luau::ConfigResolver
{
    QString root;
    QHash<QString, QString> overrides;      // module name -> editor text
    QHash<QString, size_t> seen;            // module name -> hash of the text last given to Luau
    Luau::Config config;
    std::unique_ptr<Luau::Frontend> frontend;

    QString pathOf(const QString& module) const
    {
        return QFileInfo(module).isAbsolute() ? module : QDir(root).filePath(module);
    }

    // Current text of a module: the editor's (unsaved) text, else the file.
    std::optional<QString> currentText(const QString& module) const
    {
        auto it = overrides.find(module);
        if (it != overrides.end())
            return *it;
        bool ok = false;
        QString text = readFile(pathOf(module), &ok);
        if (!ok)
            return std::nullopt;
        return text;
    }

    // FileResolver
    std::optional<Luau::SourceCode> readSource(const Luau::ModuleName& name) override
    {
        const QString module = fromStd(name);
        std::optional<QString> text = currentText(module);
        if (!text)
            return std::nullopt;
        seen[module] = qHash(*text);
        return Luau::SourceCode{toStd(*text), Luau::SourceCode::Module};
    }

    // require("scripts/utils") - paths are relative to the project folder,
    // with or without the extension (same rules as the runtime).
    std::optional<Luau::ModuleInfo> resolveModule(const Luau::ModuleInfo*, Luau::AstExpr* expr,
                                                  const Luau::TypeCheckLimits&) override
    {
        auto* str = expr->as<Luau::AstExprConstantString>();
        if (!str || root.isEmpty())
            return std::nullopt;
        const QString request = QString::fromUtf8(str->value.data, qsizetype(str->value.size));
        const QDir dir(root);
        for (const QString& candidate : {request, request + ".luau", request + ".lua", request + "/init.luau"}) {
            const QString full = QDir::cleanPath(dir.filePath(candidate));
            if (QFileInfo(full).isFile() || overrides.contains(dir.relativeFilePath(full)))
                return Luau::ModuleInfo{toStd(dir.relativeFilePath(full))};
        }
        return std::nullopt;
    }

    std::string getHumanReadableModuleName(const Luau::ModuleName& name) const override
    {
        return name;
    }

    // ConfigResolver
    const Luau::Config& getConfig(const Luau::ModuleName&, const Luau::TypeCheckLimits&) const override
    {
        return config;
    }
};

// ------------------------------------------------------------- TypeChecker

TypeChecker& TypeChecker::instance()
{
    static TypeChecker checker;
    return checker;
}

TypeChecker::TypeChecker()
    : d(std::make_unique<Impl>())
{
}

TypeChecker::~TypeChecker() = default;

void TypeChecker::setProjectRoot(const QString& root)
{
    const QString clean = root.isEmpty() ? QString() : QDir::cleanPath(root);
    if (clean == m_root)
        return;
    m_root = clean;
    d->root = clean;
    d->overrides.clear();
    reset();
}

QString TypeChecker::moduleName(const QString& filePath) const
{
    const QString abs = QDir::cleanPath(QFileInfo(filePath).absoluteFilePath());
    if (!m_root.isEmpty()) {
        const QString rel = QDir(m_root).relativeFilePath(abs);
        if (!rel.startsWith("..") && !QFileInfo(rel).isAbsolute())
            return rel;
    }
    return abs;
}

void TypeChecker::setOverride(const QString& filePath, const QString& text)
{
    d->overrides.insert(moduleName(filePath), text);
}

void TypeChecker::clearOverride(const QString& filePath)
{
    d->overrides.remove(moduleName(filePath));
}

void TypeChecker::reset()
{
    d->frontend.reset();   // rebuilt on the next check
    d->seen.clear();
}

void TypeChecker::ensureFrontend()
{
    const EditorSettings& s = EditorSettings::instance();
    const Luau::Mode mode = s.typeCheckMode == 0 ? Luau::Mode::NoCheck
                          : s.typeCheckMode == 2 ? Luau::Mode::Strict
                                                 : Luau::Mode::Nonstrict;
    if (d->frontend && d->config.mode == mode)
        return;

    d->seen.clear();
    d->config = Luau::Config();
    d->config.mode = mode;
    // Same lint set as Roblox Studio: these two are style nags.
    d->config.enabledLint.disableWarning(Luau::LintWarning::Code_LocalShadow);
    d->config.enabledLint.disableWarning(Luau::LintWarning::Code_SameLineStatement);
    d->config.enabledLint.disableWarning(Luau::LintWarning::Code_UnknownGlobal);   // the type checker reports these

    Luau::FrontendOptions options;
    options.runLintChecks = true;
    // The classic solver: in nonstrict mode it still reports API typos like
    // world.spwn(...), wrong argument types and missing module members,
    // which the new solver's nonstrict mode deliberately lets through.
    d->frontend = std::make_unique<Luau::Frontend>(Luau::SolverMode::Old, d.get(), d.get(), options);
    Luau::Frontend& fe = *d->frontend;
    Luau::registerBuiltinGlobals(fe, fe.globals);

    // The Lumen2D API.
    m_definitionErrors.clear();
    bool ok = false;
    const QString defs = readFile(":/api/lumen.d.luau", &ok);
    if (ok) {
        Luau::LoadDefinitionFileResult result =
            fe.loadDefinitionFile(fe.globals, fe.globals.globalScope, toStd(defs), "@lumen", false, false);
        if (!result.success) {
            for (const Luau::ParseError& e : result.parseResult.errors)
                m_definitionErrors += QString("lumen.d.luau:%1: %2\n")
                                          .arg(e.getLocation().begin.line + 1).arg(fromStd(e.getMessage()));
            if (result.module)
                for (const Luau::TypeError& e : result.module->errors)
                    m_definitionErrors += QString("lumen.d.luau:%1: %2\n")
                                              .arg(e.location.begin.line + 1).arg(fromStd(Luau::toString(e)));
            if (m_definitionErrors.isEmpty())
                m_definitionErrors = "lumen.d.luau failed to load";
            qWarning("TypeChecker: %s", qPrintable(m_definitionErrors));
        }
    }
    Luau::freeze(fe.globals.globalTypes);
}

QVector<Diagnostic> TypeChecker::check(const QString& filePath, const QString& text)
{
    QVector<Diagnostic> out;
    try {
        ensureFrontend();
        Luau::Frontend& fe = *d->frontend;
        const QString module = moduleName(filePath);
        d->overrides.insert(module, text);

        // Re-check whatever changed since last time (this file, or a module
        // it requires that was edited or saved).
        for (auto it = d->seen.begin(); it != d->seen.end(); ++it) {
            std::optional<QString> now = d->currentText(it.key());
            if (!now || qHash(*now) != it.value())
                fe.markDirty(toStd(it.key()));
        }

        Luau::CheckResult result = fe.check(toStd(module));

        const QList<QByteArray> lines = text.toUtf8().split('\n');
        auto add = [&](Diagnostic::Severity sev, const Luau::Location& loc, const QString& msg, const QString& code) {
            Diagnostic dg;
            dg.severity = sev;
            dg.line = int(loc.begin.line);
            dg.column = charColumn(lines, loc.begin.line, loc.begin.column);
            dg.endLine = int(loc.end.line);
            dg.endColumn = charColumn(lines, loc.end.line, loc.end.column);
            dg.message = msg;
            dg.code = code;
            out.push_back(dg);
        };

        const std::string name = toStd(module);
        Luau::TypeErrorToStringOptions opts{d.get()};
        for (const Luau::TypeError& e : result.errors)
            if (e.moduleName == name)
                add(Diagnostic::Error, e.location, fromStd(Luau::toString(e, opts)), {});

        for (const Luau::LintWarning& w : result.lintResult.errors)
            add(Diagnostic::Error, w.location, fromStd(w.text), Luau::LintWarning::getName(w.code));
        if (EditorSettings::instance().showLintWarnings)
            for (const Luau::LintWarning& w : result.lintResult.warnings)
                add(Diagnostic::Warning, w.location, fromStd(w.text), Luau::LintWarning::getName(w.code));
    } catch (const std::exception& e) {
        qWarning("TypeChecker: %s", e.what());
        reset();
    } catch (...) {
        reset();
    }
    return out;
}

} // namespace lumen
