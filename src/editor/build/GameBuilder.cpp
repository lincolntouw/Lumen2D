#include "GameBuilder.h"

#include "core/BuildInfo.h"
#include "core/LogBus.h"
#include "core/Project.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QBuffer>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QPainter>
#include <QRegularExpression>
#include <algorithm>
#include <functional>
#include <vector>

#ifdef Q_OS_WIN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#endif

namespace lumen {

namespace {

constexpr const char* PlayerExeName = "Lumen2DPlayer.exe";
constexpr const char* MarkerFile = ".lumen-build";

QString safeName(const QString& name)
{
    static const QRegularExpression bad(R"([<>:"/\\|?*\x00-\x1f])");
    QString s = QString(name).remove(bad).trimmed();
    while (s.endsWith('.'))
        s.chop(1);
    return s.isEmpty() ? QStringLiteral("Game") : s;
}

using SkipFn = std::function<bool(const QFileInfo&)>;

// Called for every file copied; false = stop (cancelled).
using FileFn = std::function<bool()>;

bool copyTree(const QString& src, const QString& dst, const SkipFn& skip, QString* error, const FileFn& onFile)
{
    if (!QDir().mkpath(dst)) {
        *error = "Cannot create folder " + QDir::toNativeSeparators(dst);
        return false;
    }
    const QFileInfoList entries =
        QDir(src).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden);
    for (const QFileInfo& entry : entries) {
        if (skip && skip(entry))
            continue;
        const QString target = QDir(dst).filePath(entry.fileName());
        if (entry.isDir()) {
            if (!copyTree(entry.absoluteFilePath(), target, skip, error, onFile))
                return false;
        } else {
            QFile::remove(target);
            if (!QFile::copy(entry.absoluteFilePath(), target)) {
                *error = "Cannot copy " + QDir::toNativeSeparators(entry.absoluteFilePath());
                return false;
            }
            if (!onFile()) {
                *error = "cancelled";
                return false;
            }
        }
    }
    return true;
}

// Files copyTree would copy (for the progress bar).
int countTree(const QString& src, const SkipFn& skip)
{
    int n = 0;
    const QFileInfoList entries =
        QDir(src).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden);
    for (const QFileInfo& entry : entries) {
        if (skip && skip(entry))
            continue;
        n += entry.isDir() ? countTree(entry.absoluteFilePath(), skip) : 1;
    }
    return n;
}

bool samePath(const QString& a, const QString& b)
{
    return QDir::cleanPath(a).compare(QDir::cleanPath(b), Qt::CaseInsensitive) == 0;
}

bool isInside(const QString& path, const QString& folder)
{
    return QDir::cleanPath(path).startsWith(QDir::cleanPath(folder) + '/', Qt::CaseInsensitive);
}

// One icon image, square, as it goes into an .ico / RT_ICON resource:
// PNG for 256 px (what Windows expects there), a 32-bit DIB for the rest
// (best compatibility with small sizes in Explorer and the taskbar).
QByteArray iconImageData(const QImage& source, int size)
{
    QImage square(size, size, QImage::Format_ARGB32);
    square.fill(Qt::transparent);
    {
        const QImage scaled = source.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        QPainter p(&square);
        p.drawImage((size - scaled.width()) / 2, (size - scaled.height()) / 2, scaled);
    }
    QByteArray out;
    if (size >= 256) {
        QBuffer buf(&out);
        buf.open(QIODevice::WriteOnly);
        square.save(&buf, "PNG");
        return out;
    }
    auto put32 = [&](quint32 v) { for (int i = 0; i < 4; ++i) out.append(char((v >> (8 * i)) & 0xff)); };
    auto put16 = [&](quint16 v) { out.append(char(v & 0xff)); out.append(char(v >> 8)); };
    const int maskStride = ((size + 31) / 32) * 4;
    // BITMAPINFOHEADER; the height counts the colour rows and the AND mask rows.
    put32(40); put32(size); put32(size * 2); put16(1); put16(32); put32(0);
    put32(quint32(size * size * 4 + maskStride * size)); put32(0); put32(0); put32(0); put32(0);
    for (int y = size - 1; y >= 0; --y) {          // bottom-up BGRA
        const QRgb* line = reinterpret_cast<const QRgb*>(square.constScanLine(y));
        for (int x = 0; x < size; ++x) {
            const QRgb c = line[x];
            out.append(char(qBlue(c))); out.append(char(qGreen(c))); out.append(char(qRed(c))); out.append(char(qAlpha(c)));
        }
    }
    for (int y = size - 1; y >= 0; --y) {          // AND mask: 1 = transparent
        QByteArray row(maskStride, 0);
        const QRgb* line = reinterpret_cast<const QRgb*>(square.constScanLine(y));
        for (int x = 0; x < size; ++x)
            if (qAlpha(line[x]) == 0)
                row[x / 8] = char(row[x / 8] | (0x80 >> (x % 8)));
        out.append(row);
    }
    return out;
}

// Replaces the icon of a Windows exe with `image` at the usual sizes.
bool setExeIcon(const QString& exePath, const QImage& image, QString* error)
{
#ifdef Q_OS_WIN
    const std::wstring path = QDir::toNativeSeparators(exePath).toStdWString();
    LPWSTR const kIcon = MAKEINTRESOURCEW(3), kGroupIcon = MAKEINTRESOURCEW(14);   // RT_ICON, RT_GROUP_ICON

    // Find any icons the exe already has, so they can be removed.
    struct Res { LPWSTR type; std::wstring name; WORD id = 0; WORD lang = 0; };
    std::vector<Res> existing;
    if (HMODULE mod = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE)) {
        struct Ctx { std::vector<Res>* list; LPWSTR type; } ctx{&existing, nullptr};
        for (LPWSTR type : {kGroupIcon, kIcon}) {
            ctx.type = type;
            EnumResourceNamesW(mod, type, [](HMODULE m, LPCWSTR t, LPWSTR name, LONG_PTR p) -> BOOL {
                EnumResourceLanguagesW(m, t, name, [](HMODULE, LPCWSTR, LPCWSTR n, WORD lang, LONG_PTR q) -> BOOL {
                    auto* c = reinterpret_cast<Ctx*>(q);
                    Res r;
                    r.type = c->type;
                    r.lang = lang;
                    if (IS_INTRESOURCE(n)) r.id = WORD(reinterpret_cast<ULONG_PTR>(n));
                    else r.name = n;
                    c->list->push_back(r);
                    return TRUE;
                }, p);
                return TRUE;
            }, reinterpret_cast<LONG_PTR>(&ctx));
        }
        FreeLibrary(mod);
    }

    HANDLE h = BeginUpdateResourceW(path.c_str(), FALSE);
    if (!h) {
        *error = "can't open the exe to set its icon";
        return false;
    }
    for (const Res& r : existing) {
        LPCWSTR name = r.name.empty() ? MAKEINTRESOURCEW(r.id) : r.name.c_str();
        UpdateResourceW(h, r.type, name, r.lang, nullptr, 0);
    }

    const WORD lang = MAKELANGID(LANG_NEUTRAL, SUBLANG_NEUTRAL);
    const int sizes[] = {16, 20, 24, 32, 40, 48, 64, 96, 128, 256};
    QByteArray group;                              // GRPICONDIR + entries
    auto put16 = [&](quint16 v) { group.append(char(v & 0xff)); group.append(char(v >> 8)); };
    auto put32 = [&](quint32 v) { put16(quint16(v & 0xffff)); put16(quint16(v >> 16)); };
    put16(0); put16(1); put16(quint16(std::size(sizes)));
    WORD id = 1;
    bool ok = true;
    for (int size : sizes) {
        QByteArray data = iconImageData(image, size);
        ok = ok && UpdateResourceW(h, kIcon, MAKEINTRESOURCEW(id), lang, data.data(), DWORD(data.size()));
        group.append(char(size >= 256 ? 0 : size));   // width (0 = 256)
        group.append(char(size >= 256 ? 0 : size));   // height
        group.append(char(0)); group.append(char(0)); // colour count, reserved
        put16(1); put16(32);                          // planes, bits per pixel
        put32(quint32(data.size()));
        put16(id++);
    }
    // "IDI_ICON1" is also the name Qt looks for as the default window icon.
    ok = ok && UpdateResourceW(h, kGroupIcon, L"IDI_ICON1", lang, group.data(), DWORD(group.size()));
    if (!EndUpdateResourceW(h, ok ? FALSE : TRUE) || !ok) {
        *error = "couldn't write the icon into the exe";
        return false;
    }
    return true;
#else
    Q_UNUSED(exePath); Q_UNUSED(image); Q_UNUSED(error);
    return true;
#endif
}

BuildResult fail(const QString& error)
{
    log().error("Build failed: " + error);
    BuildResult r;
    r.error = error;
    return r;
}

} // namespace

QString GameBuilder::runtimeDir()
{
    // Tests point this at the build's runtime folder.
    if (const QByteArray dir = qgetenv("LUMEN_RUNTIME_DIR"); !dir.isEmpty())
        return QString::fromLocal8Bit(dir);
    return QDir(QCoreApplication::applicationDirPath()).filePath("runtime");
}

QString GameBuilder::defaultOutputDir(const Project& project, bool demo)
{
    return project.absolute("builds/" + safeName(project.name) + (demo ? " (Demo)" : ""));
}

QString GameBuilder::exeNameFor(const Project& project)
{
    return safeName(project.name) + ".exe";
}

BuildResult GameBuilder::build(const Project& project, const BuildOptions& options, const BuildCallbacks& callbacks)
{
    log().system(QStringLiteral("Building %1 (%2)...").arg(project.name, options.demo ? "demo" : "release"));

    int done = 0, total = 0;
    QString stage;
    auto report = [&](const QString& newStage) {
        stage = newStage;
        if (callbacks.progress)
            callbacks.progress(stage, done, total);
    };
    auto isCancelled = [&] { return callbacks.cancelled && callbacks.cancelled(); };
    report("Checking");

    const QString runtime = runtimeDir();
    if (!QFile::exists(QDir(runtime).filePath(PlayerExeName)))
        return fail("player runtime not found in " + QDir::toNativeSeparators(runtime)
                    + " - build the Lumen2DPlayer target first.");

    const QString out = QDir::cleanPath(QDir(options.outputDir).absolutePath());
    const QString root = QDir::cleanPath(project.rootDir);
    if (samePath(out, root) || isInside(root, out))
        return fail("the output folder can't be the project folder or one of its parents.");

    // Read the icon first, so a bad path doesn't cost the previous build.
    QImage icon;
    if (!project.icon.isEmpty()) {
        icon = QImageReader(project.absolute(project.icon)).read();
        if (icon.isNull())
            return fail("the icon " + project.icon + " couldn't be read as an image.");
    }

    // Only ever clear folders that a previous build created.
    QDir outDir(out);
    if (outDir.exists() && !outDir.isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden)) {
        if (!QFile::exists(outDir.filePath(MarkerFile)))
            return fail("output folder " + QDir::toNativeSeparators(out)
                        + " isn't empty and wasn't created by Lumen2D. Pick an empty folder.");
        report("Clearing the previous build");
        if (!outDir.removeRecursively())
            return fail("could not clear the previous build (is the game still running?)");
    }
    if (!QDir().mkpath(out))
        return fail("cannot create folder " + QDir::toNativeSeparators(out));
    // Marked from the start, so a failed or cancelled build can be cleared next time.
    {
        QFile marker(outDir.filePath(MarkerFile));
        if (marker.open(QIODevice::WriteOnly))
            marker.write("Created by Lumen2D. This folder is replaced on every build.\n");
    }
    // From here on, a cancel removes the half-written folder.
    auto cancelled = [&] {
        outDir.removeRecursively();
        log().warning("Build cancelled.");
        BuildResult r;
        r.cancelled = true;
        r.error = "cancelled";
        return r;
    };

    // Skip the runtime's own log and debugger files (.pdb/.ilk) - players don't need them.
    const SkipFn skipRuntime = [](const QFileInfo& f) {
        const QString ext = f.suffix().toLower();
        return f.fileName() == "log.txt" || ext == "pdb" || ext == "ilk";
    };
    // The project folder minus build output and dot-folders.
    const QString gameDir = outDir.filePath("game");
    const SkipFn skipProject = [&](const QFileInfo& f) {
        const QString path = f.absoluteFilePath();
        if (samePath(path, out) || f.fileName().startsWith('.'))
            return true;
        return samePath(f.absolutePath(), root) && f.fileName() == "builds";
    };
    report("Counting files");
    total = countTree(runtime, skipRuntime) + countTree(root, skipProject);

    // Report about 200 times per build, not once per file.
    const int step = std::max(1, total / 200);
    const FileFn onFile = [&] {
        ++done;
        if (callbacks.progress && (done % step == 0 || done == total))
            callbacks.progress(stage, done, total);
        return !isCancelled();
    };

    QString error;

    // 1. Runtime (player exe + Qt DLLs).
    report("Copying the player");
    if (!copyTree(runtime, out, skipRuntime, &error, onFile))
        return error == "cancelled" ? cancelled() : fail(error);

    const QString exePath = outDir.filePath(exeNameFor(project));
    if (!samePath(exePath, outDir.filePath(PlayerExeName))
        && !QFile::rename(outDir.filePath(PlayerExeName), exePath))
        return fail("could not rename the player exe to " + exeNameFor(project));

    // The exe icon, if the project has one.
    if (!icon.isNull()) {
        report("Setting the icon");
        if (!setExeIcon(exePath, icon, &error))
            return fail(error);
        log().system("Set the exe icon from " + project.icon);
    }
    if (isCancelled())
        return cancelled();

    // 2. Game data.
    report("Copying game files");
    if (!copyTree(root, gameDir, skipProject, &error, onFile))
        return error == "cancelled" ? cancelled() : fail(error);

    // 3. Always write a project.lumen + build.json the player can read.
    report("Writing build info");
    Project exported = project;
    exported.rootDir = gameDir;
    if (!exported.save(&error))
        return fail(error);

    BuildInfo info;
    info.demo = options.demo;
    info.builtAt = QDateTime::currentDateTime().toString(Qt::ISODate);
    if (!info.saveToFolder(gameDir, &error))
        return fail(error);

    done = total;
    report("Done");
    log().system(QStringLiteral("Build succeeded: %1 files -> %2")
                     .arg(done)
                     .arg(QDir::toNativeSeparators(exePath)));
    BuildResult r;
    r.ok = true;
    r.exePath = exePath;
    return r;
}

} // namespace lumen
