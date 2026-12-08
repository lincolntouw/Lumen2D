#include "core/EntityPainter.h"

#include <QDir>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QHash>

#include <cmath>

namespace lumen {

namespace {

bool isFontFile(const QString& font)
{
    const QString lower = font.toLower();
    return lower.endsWith(".ttf") || lower.endsWith(".otf") || lower.endsWith(".ttc");
}

// The family to draw with: a font file in the project is loaded once (by
// absolute path) and its family used. "" = the default font.
QString fontFamily(const QString& font, const QString& projectRoot)
{
    if (font.isEmpty() || !isFontFile(font))
        return font;
    static QHash<QString, QString> loaded;   // absolute path -> family ("" = couldn't load)
    const QString path = QDir::cleanPath(QDir(projectRoot).absoluteFilePath(font));
    auto it = loaded.find(path);
    if (it == loaded.end()) {
        const int id = QFontDatabase::addApplicationFont(path);
        it = loaded.insert(path, id >= 0 ? QFontDatabase::applicationFontFamilies(id).value(0) : QString());
    }
    return *it;
}

int alignmentFlags(const Entity& e)
{
    int flags = 0;
    switch (e.textXAlign) {
    case TextAlign::Start: flags |= Qt::AlignLeft; break;
    case TextAlign::End:   flags |= Qt::AlignRight; break;
    default:               flags |= Qt::AlignHCenter; break;
    }
    switch (e.textYAlign) {
    case TextAlign::Start: flags |= Qt::AlignTop; break;
    case TextAlign::End:   flags |= Qt::AlignBottom; break;
    default:               flags |= Qt::AlignVCenter; break;
    }
    if (e.textWrap)
        flags |= Qt::TextWordWrap;
    return flags;
}

// textScaled: the biggest whole pixel size at which the text fits the box.
// Remembered per text/font/box, since it's a search and runs every frame.
int fittedSize(QFont font, const Entity& e, int flags)
{
    static QHash<QString, int> cache;
    const QString key = QStringLiteral("%1|%2|%3|%4|%5").arg(font.toString()).arg(e.w).arg(e.h).arg(flags).arg(e.text);
    if (auto it = cache.constFind(key); it != cache.constEnd())
        return *it;

    int lo = 1, hi = std::max(1, int(std::ceil(std::max(e.w, e.h))));
    while (lo < hi) {   // largest size that fits
        const int mid = (lo + hi + 1) / 2;
        font.setPixelSize(mid);
        const QRectF need = QFontMetricsF(font).boundingRect(QRectF(0, 0, e.w, 1e6), flags & ~Qt::AlignVertical_Mask, e.text);
        if (need.width() <= e.w + 0.5 && need.height() <= e.h + 0.5)
            lo = mid;
        else
            hi = mid - 1;
    }
    if (cache.size() > 4000)
        cache.clear();
    cache.insert(key, lo);
    return lo;
}

} // namespace

QFont entityFont(const Entity& e, const QString& projectRoot)
{
    QFont font;
    const QString family = fontFamily(e.font, projectRoot);
    if (!family.isEmpty())
        font.setFamilies({family});
    font.setPixelSize(std::max(1, int(std::lround(e.textSize))));
    font.setBold(e.bold);
    font.setItalic(e.italic);
    font.setUnderline(e.underline);
    return font;
}

void paintEntity(QPainter& p, const Entity& e, const QPixmap* image, const QString& projectRoot)
{
    p.save();
    p.translate(e.x + e.w / 2, e.y + e.h / 2);
    if (e.rotation != 0)
        p.rotate(e.rotation);
    const QRectF box(-e.w / 2, -e.h / 2, e.w, e.h);

    if (image && !image->isNull())
        p.drawPixmap(box, *image, image->rect());
    else
        p.fillRect(box, e.color);

    if (!e.text.isEmpty() && e.textColor.alpha() > 0) {
        QFont font = entityFont(e, projectRoot);
        const int flags = alignmentFlags(e);
        if (e.textScaled && e.w > 0 && e.h > 0)
            font.setPixelSize(fittedSize(font, e, flags));
        p.setFont(font);
        p.setPen(e.textColor);
        p.drawText(box, flags, e.text);
    }
    p.restore();
}

void paintGrid(QPainter& p, const QSize& size, const QPointF& camera, double zoom, double step)
{
    const double s = step * zoom;
    if (s >= 6) {
        p.setPen(QColor(255, 255, 255, 18));
        const double ox = std::fmod(-camera.x() * zoom, s);
        const double oy = std::fmod(-camera.y() * zoom, s);
        for (double x = ox; x < size.width(); x += s)
            p.drawLine(QPointF(x, 0), QPointF(x, size.height()));
        for (double y = oy; y < size.height(); y += s)
            p.drawLine(QPointF(0, y), QPointF(size.width(), y));
    }
    // World origin axes.
    const QPointF origin = -camera * zoom;
    p.setPen(QColor(255, 255, 255, 45));
    p.drawLine(QPointF(origin.x(), 0), QPointF(origin.x(), size.height()));
    p.drawLine(QPointF(0, origin.y()), QPointF(size.width(), origin.y()));
}

} // namespace lumen
