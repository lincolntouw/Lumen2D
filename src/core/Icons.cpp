#include "core/Icons.h"

#include "core/Theme.h"

#include <QHash>
#include <QIconEngine>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPixmapCache>
#include <QSvgRenderer>

namespace lumen::icons {

namespace {

// name -> inner SVG markup on a 24x24 grid (lucide style: no fill, round
// 2px strokes). Drawn in this project's own hand; lucide icons can be
// pasted in directly.
const QHash<QString, const char*>& table()
{
    static const QHash<QString, const char*> t = {
        // entities
        {"circle", R"(<circle cx="12" cy="12" r="9"/>)"},
        {"triangle", R"(<path d="M12 3.5 21 20H3z"/>)"},
        {"link", R"(<path d="M10 13a5 5 0 0 0 7.54.54l3-3a5 5 0 0 0-7.07-7.07l-1.72 1.71"/><path d="M14 11a5 5 0 0 0-7.54-.54l-3 3a5 5 0 0 0 7.07 7.07l1.71-1.71"/>)"},
        {"radio", R"(<circle cx="12" cy="12" r="2"/><path d="M7.8 16.2a6 6 0 0 1 0-8.4M16.2 7.8a6 6 0 0 1 0 8.4M4.9 19.1a10 10 0 0 1 0-14.2M19.1 4.9a10 10 0 0 1 0 14.2"/>)"},
        // code completion kinds
        {"function", R"(<rect x="3" y="3" width="18" height="18" rx="2"/><path d="M9 17c2 0 2.8-1 2.8-2.8V10c0-2 1-3.3 3.2-3M9 11.2h5.7"/>)"},
        {"method", R"(<path d="M21 8 12 3 3 8v8l9 5 9-5z"/><path d="m3 8 9 5 9-5M12 13v8"/>)"},
        {"property", R"(<path d="M14.7 6.3a1 1 0 0 0 0 1.4l1.6 1.6a1 1 0 0 0 1.4 0l3.8-3.8a6 6 0 0 1-7.9 7.9l-6.9 6.9a2.1 2.1 0 0 1-3-3l6.9-6.9a6 6 0 0 1 7.9-7.9z"/>)"},
        {"library", R"(<path d="M8 3H7a2 2 0 0 0-2 2v5a2 2 0 0 1-2 2 2 2 0 0 1 2 2v5a2 2 0 0 0 2 2h1M16 21h1a2 2 0 0 0 2-2v-5a2 2 0 0 1 2-2 2 2 0 0 1-2-2V5a2 2 0 0 0-2-2h-1"/>)"},
        {"class", R"(<path d="M5.5 8.5 9 12l-3.5 3.5L2 12zM12 2l3.5 3.5L12 9 8.5 5.5zM18.5 8.5 22 12l-3.5 3.5L15 12zM12 15l3.5 3.5L12 22l-3.5-3.5z"/>)"},
        {"variable", R"(<path d="M8 21s-4-3-4-9 4-9 4-9M16 3s4 3 4 9-4 9-4 9M15 9l-6 6M9 9l6 6"/>)"},
        {"keyword", R"(<path d="M4 7V5h16v2M12 5v14M9 19h6"/>)"},
        // files & folders
        {"folder", R"(<path d="M3 6a2 2 0 0 1 2-2h4l2 3h8a2 2 0 0 1 2 2v9a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z"/>)"},
        {"folder-open", R"(<path d="M3 18V6a2 2 0 0 1 2-2h4l2 3h7a2 2 0 0 1 2 2v1"/><path d="M3 18l2.6-7a2 2 0 0 1 1.9-1.3H21l-3 8.7a2 2 0 0 1-1.9 1.6H5a2 2 0 0 1-2-2z"/>)"},
        {"folder-plus", R"(<path d="M3 6a2 2 0 0 1 2-2h4l2 3h8a2 2 0 0 1 2 2v9a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z"/><path d="M12 10v6M9 13h6"/>)"},
        {"rotate-cw", R"(<path d="M21 12a9 9 0 1 1-9-9c2.52 0 4.93 1 6.74 2.74L21 8"/><path d="M21 3v5h-5"/>)"},
        {"rotate-ccw", R"(<path d="M3 12a9 9 0 1 0 9-9 9.75 9.75 0 0 0-6.74 2.74L3 8"/><path d="M3 3v5h5"/>)"},
        {"group", R"(<path d="M3 7V5c0-1.1.9-2 2-2h2"/><path d="M17 3h2c1.1 0 2 .9 2 2v2"/><path d="M21 17v2c0 1.1-.9 2-2 2h-2"/><path d="M7 21H5c-1.1 0-2-.9-2-2v-2"/><rect width="7" height="5" x="7" y="7" rx="1"/><rect width="7" height="5" x="10" y="12" rx="1"/>)"},
        {"folder-output", R"(<path d="M21 12V9a2 2 0 0 0-2-2h-8l-2-3H5a2 2 0 0 0-2 2v12a2 2 0 0 0 2 2h7"/><path d="M16 16h6M19 13l3 3-3 3"/>)"},
        {"file", R"(<path d="M14 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8z"/><path d="M14 3v5h5"/>)"},
        {"file-plus", R"(<path d="M14 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8z"/><path d="M14 3v5h5M12 11v6M9 14h6"/>)"},
        {"file-code", R"(<path d="M14 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8z"/><path d="M14 3v5h5M10 12l-2 2.5 2 2.5M14 12l2 2.5-2 2.5"/>)"},
        {"file-open", R"(<path d="M14 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h4"/><path d="M14 3v5h5v4"/><path d="M15 15h6M18 12l3 3-3 3"/>)"},
        {"image", R"(<rect x="3" y="3" width="18" height="18" rx="2"/><circle cx="9" cy="9" r="2"/><path d="M21 15l-5-5L5 21"/>)"},
        {"music", R"(<path d="M9 18V5l12-2v13"/><circle cx="6" cy="18" r="3"/><circle cx="18" cy="16" r="3"/>)"},
        {"layers", R"(<path d="M12 3l9 4.5-9 4.5-9-4.5z"/><path d="M3 12l9 4.5 9-4.5"/><path d="M3 16.5L12 21l9-4.5"/>)"},
        {"box", R"(<path d="M21 8l-9-5-9 5v8l9 5 9-5z"/><path d="M3 8l9 5 9-5M12 13v8"/>)"},
        {"square", R"(<rect x="4" y="4" width="16" height="16" rx="2"/>)"},
        {"type", R"(<path d="M4 7V4h16v3M9 20h6M12 4v16"/>)"},
        {"settings-file", R"(<path d="M14 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8z"/><path d="M14 3v5h5"/><circle cx="12" cy="14" r="2.5"/>)"},

        // file menu
        {"save", R"(<path d="M5 3h11l5 5v11a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2z"/><path d="M7 3v5h8M7 21v-7h10v7"/>)"},
        {"save-all", R"(<path d="M7 5h10l4 4v10a2 2 0 0 1-2 2H9a2 2 0 0 1-2-2z"/><path d="M10 5v4h6M10 21v-5h8v5M3 8v11a2 2 0 0 0 2 2"/>)"},
        {"settings", R"(<path d="M4 6h9M17 6h3M4 12h3M11 12h9M4 18h11M19 18h1"/><circle cx="15" cy="6" r="2"/><circle cx="9" cy="12" r="2"/><circle cx="17" cy="18" r="2"/>)"},
        {"log-out", R"(<path d="M9 21H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h4M16 17l5-5-5-5M21 12H9"/>)"},
        {"x", R"(<path d="M18 6L6 18M6 6l12 12"/>)"},

        // edit menu
        {"undo", R"(<path d="M9 14L4 9l5-5"/><path d="M4 9h11a5 5 0 0 1 0 10h-3"/>)"},
        {"redo", R"(<path d="M15 14l5-5-5-5"/><path d="M20 9H9a5 5 0 0 0 0 10h3"/>)"},
        {"scissors", R"(<circle cx="6" cy="6" r="3"/><circle cx="6" cy="18" r="3"/><path d="M20 4L8.1 15.9M14.5 14.5L20 20M8.1 8.1L12 12"/>)"},
        {"copy", R"(<rect x="8" y="8" width="13" height="13" rx="2"/><path d="M4 16V5a2 2 0 0 1 2-2h11"/>)"},
        {"clipboard", R"(<rect x="8" y="2" width="8" height="4" rx="1"/><path d="M16 4h2a2 2 0 0 1 2 2v14a2 2 0 0 1-2 2H6a2 2 0 0 1-2-2V6a2 2 0 0 1 2-2h2"/>)"},
        {"trash", R"(<path d="M3 6h18M8 6V4h8v2M6 6l1 14a2 2 0 0 0 2 2h6a2 2 0 0 0 2-2l1-14"/>)"},
        {"select-all", R"(<path d="M5 3a2 2 0 0 0-2 2M19 3a2 2 0 0 1 2 2M21 19a2 2 0 0 1-2 2M5 21a2 2 0 0 1-2-2M9 3h1M14 3h1M9 21h1M14 21h1M3 9v1M3 14v1M21 9v1M21 14v1"/><rect x="8" y="8" width="8" height="8" rx="1"/>)"},
        {"search", R"(<circle cx="11" cy="11" r="7"/><path d="M21 21l-4.3-4.3"/>)"},
        {"replace", R"(<path d="M4 8h12l-3-3M20 16H8l3 3"/>)"},
        {"corner-down-right", R"(<path d="M15 10l5 5-5 5"/><path d="M4 4v7a4 4 0 0 0 4 4h12"/>)"},
        {"comment", R"(<path d="M10 4L6 20M18 4l-4 16"/>)"},
        {"sparkles", R"(<path d="M11 3l1.8 4.9L17.7 9.7l-4.9 1.8L11 16.4l-1.8-4.9L4.3 9.7l4.9-1.8z"/><path d="M19 14v6M16 17h6"/>)"},
        {"duplicate", R"(<rect x="8" y="8" width="13" height="13" rx="2"/><path d="M4 16V5a2 2 0 0 1 2-2h11M14.5 11.5v6M11.5 14.5h6"/>)"},

        // view menu
        {"zoom-in", R"(<circle cx="11" cy="11" r="7"/><path d="M21 21l-4.3-4.3M11 8v6M8 11h6"/>)"},
        {"zoom-out", R"(<circle cx="11" cy="11" r="7"/><path d="M21 21l-4.3-4.3M8 11h6"/>)"},
        {"flip-h", R"(<path d="M12 3v18" stroke-dasharray="2 2"/><path d="M8 7L3 12l5 5V7z"/><path d="M16 7l5 5-5 5V7z"/>)"},
        {"flip-v", R"(<path d="M3 12h18" stroke-dasharray="2 2"/><path d="M7 8l5-5 5 5H7z"/><path d="M7 16l5 5 5-5H7z"/>)"},
        {"fit", R"(<path d="M15 3h6v6M9 21H3v-6M21 3l-7 7M3 21l7-7"/>)"},
        {"actual-size", R"(<rect x="3" y="5" width="18" height="14" rx="2"/><path d="M8 10v5M7 10h1M15 10v5M14 10h1M11.5 11v.01M11.5 14v.01"/>)"},
        {"eraser", R"(<path d="M7 21L3 17a2 2 0 0 1 0-2.8L13.2 4a2 2 0 0 1 2.8 0l4 4a2 2 0 0 1 0 2.8L10 21z"/><path d="M21 21H7M8.5 9.5l6 6"/>)"},
        {"layout", R"(<rect x="3" y="3" width="18" height="18" rx="2"/><path d="M3 9h18M9 21V9"/>)"},
        {"grid", R"(<rect x="3" y="3" width="18" height="18" rx="2"/><path d="M3 9h18M3 15h18M9 3v18M15 3v18"/>)"},
        {"magnet", R"(<path d="M6 15a6 6 0 0 0 12 0V3h-4v12a2 2 0 0 1-4 0V3H6z"/><path d="M6 7h4M14 7h4"/>)"},
        {"scan", R"(<path d="M3 7V5a2 2 0 0 1 2-2h2M17 3h2a2 2 0 0 1 2 2v2M21 17v2a2 2 0 0 1-2 2h-2M7 21H5a2 2 0 0 1-2-2v-2"/><rect x="8" y="8" width="8" height="8" rx="1"/>)"},
        {"crosshair", R"(<circle cx="12" cy="12" r="9"/><path d="M22 12h-5M7 12H2M12 7V2M12 22v-5"/>)"},
        {"pointer", R"(<path d="M4 3l7 17 2.5-7.5L21 10z"/><path d="M13.5 13.5L19 19"/>)"},

        // build & run
        {"play", R"(<path d="M7 4l13 8-13 8z"/>)"},
        {"stop", R"(<rect x="5" y="5" width="14" height="14" rx="2"/>)"},
        {"pause", R"(<rect x="6" y="4" width="4" height="16" rx="1"/><rect x="14" y="4" width="4" height="16" rx="1"/>)"},
        {"refresh", R"(<path d="M21 12a9 9 0 0 1-15.5 6.2L3 16M3 12a9 9 0 0 1 15.5-6.2L21 8"/><path d="M21 3v5h-5M3 21v-5h5"/>)"},
        {"play-circle", R"(<circle cx="12" cy="12" r="9"/><path d="M10 8.5l5.5 3.5-5.5 3.5z"/>)"},
        {"monitor-play", R"(<rect x="2" y="3" width="20" height="14" rx="2"/><path d="M8 21h8M12 17v4M10 7.5l4.5 2.5-4.5 2.5z"/>)"},
        {"package", R"(<path d="M21 8l-9-5-9 5v8l9 5 9-5z"/><path d="M3 8l9 5 9-5M12 13v8M7.5 5.5l9 5"/>)"},
        {"bug", R"(<rect x="7" y="7" width="10" height="13" rx="5"/><path d="M12 11v9M9 4l1.5 2.5M15 4l-1.5 2.5M3 13h4M17 13h4M4 8l3 2M20 8l-3 2M4 19l3-2M20 19l-3-2"/>)"},

        // help & status
        {"book-open", R"(<path d="M2 4h6a4 4 0 0 1 4 4v13a3 3 0 0 0-3-3H2z"/><path d="M22 4h-6a4 4 0 0 0-4 4v13a3 3 0 0 1 3-3h7z"/>)"},
        {"info", R"(<circle cx="12" cy="12" r="9"/><path d="M12 16v-4M12 8h.01"/>)"},
        {"alert-triangle", R"(<path d="M10.3 3.9L1.8 18a2 2 0 0 0 1.7 3h17a2 2 0 0 0 1.7-3L13.7 3.9a2 2 0 0 0-3.4 0z"/><path d="M12 9v4M12 17h.01"/>)"},
        {"x-circle", R"(<circle cx="12" cy="12" r="9"/><path d="M15 9l-6 6M9 9l6 6"/>)"},
        {"check-circle", R"(<circle cx="12" cy="12" r="9"/><path d="M8 12l3 3 5-6"/>)"},
        {"terminal", R"(<path d="M4 17l6-6-6-6M12 19h8"/>)"},
        {"list-tree", R"(<path d="M21 12h-8M21 6H8M21 18h-8M3 6v4a2 2 0 0 0 2 2h3M3 10v6a2 2 0 0 0 2 2h3"/>)"},
        {"sliders", R"(<path d="M4 21v-7M4 10V3M12 21v-9M12 8V3M20 21v-5M20 12V3M1 14h6M9 8h6M17 16h6"/>)"},
        {"plus", R"(<path d="M12 5v14M5 12h14"/>)"},
        {"home", R"(<path d="M3 10l9-7 9 7v10a2 2 0 0 1-2 2h-4v-7H9v7H5a2 2 0 0 1-2-2z"/>)"},
    };
    return t;
}

// Paints an SVG snippet in the theme colour (or a fixed tint) at any size.
class LineIconEngine : public QIconEngine
{
public:
    LineIconEngine(QString name, QColor tint) : m_name(std::move(name)), m_tint(tint) {}

    void paint(QPainter* p, const QRect& rect, QIcon::Mode mode, QIcon::State) override
    {
        QSvgRenderer renderer(svg(colorFor(mode)));
        renderer.render(p, QRectF(rect));
    }

    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override
    {
        return scaledPixmap(size, mode, state, 1.0);
    }

    QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal scale) override
    {
        const QColor color = colorFor(mode);
        const QSize px = size * scale;
        const QString key = QStringLiteral("lumen-icon:%1:%2:%3x%4")
                                .arg(m_name, color.name(QColor::HexArgb)).arg(px.width()).arg(px.height());
        QPixmap pm;
        if (QPixmapCache::find(key, &pm))
            return pm;
        pm = QPixmap(px);
        pm.fill(Qt::transparent);
        {
            QPainter p(&pm);
            paint(&p, QRect(QPoint(), px), mode, state);
        }
        pm.setDevicePixelRatio(scale);
        QPixmapCache::insert(key, pm);
        return pm;
    }

    QIconEngine* clone() const override { return new LineIconEngine(m_name, m_tint); }
    QString key() const override { return QStringLiteral("LumenLineIcon"); }

private:
    QColor colorFor(QIcon::Mode mode) const
    {
        const theme::Colors& c = theme::colors();
        if (mode == QIcon::Disabled)
            return c.dimText;
        if (m_tint.isValid())
            return m_tint;
        return mode == QIcon::Selected ? QColor(Qt::white) : c.text;
    }

    QByteArray svg(const QColor& color) const
    {
        const char* body = table().value(m_name, R"(<rect x="4" y="4" width="16" height="16" rx="2"/>)");
        return QByteArrayLiteral("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
                                 "stroke-width='2' stroke-linecap='round' stroke-linejoin='round' stroke='")
               + color.name().toLatin1() + QByteArrayLiteral("'>") + body + QByteArrayLiteral("</svg>");
    }

    QString m_name;
    QColor m_tint;
};

} // namespace

QIcon get(const QString& name, const QColor& tint)
{
    return QIcon(new LineIconEngine(name, tint));
}

QStringList names()
{
    QStringList list = table().keys();
    list.sort();
    return list;
}

QIcon folder()  { return get("folder", QColor("#e2a93b")); }
QIcon script()  { return get("file-code", QColor("#3a8ee6")); }
QIcon image()   { return get("image", QColor("#43a047")); }
QIcon audio()   { return get("music", QColor("#9c6ade")); }
QIcon scene()   { return get("layers", QColor("#26a69a")); }
QIcon file()    { return get("file"); }
QIcon play()    { return get("play", QColor("#43a047")); }
QIcon stop()    { return get("stop", QColor("#e53935")); }
QIcon build()   { return get("package", QColor("#c4894a")); }

QIcon logo()
{
    static const QIcon icon = [] {
        QPixmap pm(64, 64);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#3a8ee6"));
        p.drawRoundedRect(QRectF(8, 8, 48, 48), 10, 10);
        p.setPen(QPen(Qt::white, 6.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(QPolygonF({QPointF(24, 20), QPointF(24, 44), QPointF(42, 44)}));
        return QIcon(pm);
    }();
    return icon;
}

QIcon project() { return logo(); }

QIcon forFile(const QFileInfo& info)
{
    if (info.isDir())
        return folder();
    const QString ext = info.suffix().toLower();
    if (ext == "luau" || ext ==  "lua")
        return script();
    if (ext == "lumen")
        return project();
    if (ext == "scene")
        return scene();
    if (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "bmp" || ext == "gif" || ext == "svg")
        return image();
    if (ext == "wav" || ext == "ogg" || ext == "mp3" || ext == "flac")
        return audio();
    if (ext == "json" || ext == "md" || ext == "txt")
        return get("file", theme::colors().dimText);
    return file();
}

} // namespace lumen::icons
