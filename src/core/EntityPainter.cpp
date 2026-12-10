#include "core/EntityPainter.h"

#include "core/Physics.h"

#include <QDir>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QHash>
#include <QPainterPath>
#include <QTextLayout>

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

void setEntityRenderHints(QPainter& p, bool antialiasing, double zoom)
{
    p.setRenderHint(QPainter::Antialiasing, antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing, antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform, antialiasing && zoom < 1.0);
}

std::unique_ptr<QTextLayout> entityTextLayout(const Entity& e, const QString& projectRoot)
{
    if (e.text.isEmpty())
        return nullptr;
    const QRectF box(-e.w / 2, -e.h / 2, e.w, e.h);
    QFont font = entityFont(e, projectRoot);
    if (e.textScaled && e.w > 0 && e.h > 0)
        font.setPixelSize(fittedSize(font, e, alignmentFlags(e)));
    QString text = e.text;
    text.replace(QChar('\n'), QChar::LineSeparator);
    auto layout = std::make_unique<QTextLayout>(text, font);
    QTextOption option;
    option.setWrapMode(e.textWrap ? QTextOption::WordWrap : QTextOption::NoWrap);
    layout->setTextOption(option);
    layout->setCacheEnabled(true);

    layout->beginLayout();
    double height = 0;
    for (QTextLine line = layout->createLine(); line.isValid(); line = layout->createLine()) {
        line.setLineWidth(e.textWrap ? std::max(1.0, e.w) : 1e6);
        line.setPosition(QPointF(0, height));
        height += line.height();
    }
    layout->endLayout();

    // Align like QPainter::drawText does: each line on its own, the block as a whole.
    double top = box.top();
    if (e.textYAlign == TextAlign::Center) top += (box.height() - height) / 2;
    else if (e.textYAlign == TextAlign::End) top += box.height() - height;
    for (int i = 0; i < layout->lineCount(); ++i) {
        QTextLine line = layout->lineAt(i);
        const double w = line.naturalTextWidth();
        double x = box.left();
        if (e.textXAlign == TextAlign::Center) x += (box.width() - w) / 2;
        else if (e.textXAlign == TextAlign::End) x += box.width() - w;
        line.setPosition(QPointF(x, top + line.y()));
    }
    return layout;
}

int entityTextCursorAt(const Entity& e, const QString& projectRoot, QPointF local)
{
    const auto layout = entityTextLayout(e, projectRoot);
    if (!layout || layout->lineCount() == 0)
        return -1;
    // The line under the point (above the first: the first; below the last: the last).
    QTextLine line = layout->lineAt(0);
    for (int i = 0; i < layout->lineCount(); ++i) {
        line = layout->lineAt(i);
        if (local.y() < line.y() + line.height())
            break;
    }
    return line.xToCursor(local.x());
}

namespace {

// The entity's image (its frame, for a spritesheet), mirrored if flipped.
void drawImage(QPainter& p, const Entity& e, const QPixmap& image, const QRectF& box)
{
    const int columns = std::max(1, e.sheetColumns), rows = std::max(1, e.sheetRows);
    QRectF source = image.rect();
    if (columns > 1 || rows > 1) {
        const double cw = double(image.width()) / columns, ch = double(image.height()) / rows;
        const int cell = std::clamp(e.frame - 1, 0, columns * rows - 1);
        source = QRectF((cell % columns) * cw, (cell / columns) * ch, cw, ch);
    }
    if (e.flipX || e.flipY) {
        p.save();
        p.scale(e.flipX ? -1 : 1, e.flipY ? -1 : 1);   // the box is centred on 0, 0
        p.drawPixmap(box, image, source);
        p.restore();
    } else {
        p.drawPixmap(box, image, source);
    }
}

} // namespace

void paintEntity(QPainter& p, const Entity& e, const QPixmap* image, const QString& projectRoot,
                 const TextSelection* selection)
{
    p.save();
    p.translate(e.x + e.w / 2, e.y + e.h / 2);
    if (e.rotation != 0)
        p.rotate(e.rotation);
    const QRectF box(-e.w / 2, -e.h / 2, e.w, e.h);

    if (e.shape == EntityShape::Box || (e.shape == EntityShape::Polygon && physics::polygonHull(e).isEmpty())) {
        if (image && !image->isNull())
            drawImage(p, e, *image, box);
        else
            p.fillRect(box, e.color);
    } else {
        QPainterPath path;
        if (e.shape == EntityShape::Circle) {
            const double r = physics::circleRadius(e);
            path.addEllipse(QPointF(0, 0), r, r);
        } else {
            path.addPolygon(physics::polygonHull(e));
            path.closeSubpath();
        }
        if (image && !image->isNull()) {
            p.save();
            p.setClipPath(path, Qt::IntersectClip);
            drawImage(p, e, *image, box);
            p.restore();
        } else {
            p.fillPath(path, e.color);
        }
    }

    if (e.textSelectable && !e.text.isEmpty() && e.textColor.alpha() > 0) {
        // Same look, but through QTextLayout, which can also show a selection.
        if (const auto layout = entityTextLayout(e, projectRoot)) {
            QList<QTextLayout::FormatRange> ranges;
            if (selection && !selection->isEmpty()) {
                QTextLayout::FormatRange r;
                r.start = std::min(selection->start, selection->end);
                r.length = std::abs(selection->end - selection->start);
                QColor highlight("#3d8bfd");
                highlight.setAlpha(150);
                r.format.setBackground(highlight);
                r.format.setForeground(Qt::white);
                ranges << r;
            }
            p.setPen(e.textColor);
            layout->draw(&p, QPointF(0, 0), ranges);
        }
    } else if (!e.text.isEmpty() && e.textColor.alpha() > 0) {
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
