#include "ImageDocument.h"

#include "core/Icons.h"

#include "core/Theme.h"

#include <QAction>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QLabel>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QSaveFile>
#include <QToolBar>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <functional>
#include <cmath>

namespace lumen {

// The zoomable, pannable view. Zoom is in screen pixels per image pixel.
class ImageCanvas : public QWidget
{
public:
    explicit ImageCanvas(QWidget* parent) : QWidget(parent)
    {
        setMouseTracking(true);
        setFocusPolicy(Qt::StrongFocus);
        setMinimumSize(100, 100);
    }

    std::function<void()> onViewChanged;

    void setImage(const QImage& image, bool keepView)
    {
        const QSize old = m_image.size();
        m_image = image;
        m_pixmap = QPixmap::fromImage(image);
        if (!keepView || old.isEmpty())
            fit();
        else
            update();
    }

    double zoom() const { return m_zoom; }

    void fit()
    {
        if (m_image.isNull() || width() < 2) {
            m_fitPending = true;
            return;
        }
        const double margin = 24;
        const double z = std::min((width() - margin) / m_image.width(), (height() - margin) / m_image.height());
        // Small images (sprites) get a whole-number zoom so pixels stay square.
        m_zoom = z >= 1 ? std::clamp(std::floor(z), 1.0, 16.0) : std::max(z, MinZoom);
        m_centre = QPointF(m_image.width() / 2.0, m_image.height() / 2.0);
        m_fitPending = false;
        changed();
    }

    void setZoom(double z, QPointF aroundScreen = QPointF(-1, -1))
    {
        z = std::clamp(z, MinZoom, 64.0);
        if (aroundScreen.x() < 0)
            aroundScreen = QPointF(width() / 2.0, height() / 2.0);
        const QPointF before = toImage(aroundScreen);
        m_zoom = z;
        m_centre += before - toImage(aroundScreen);   // keep that image point under the mouse
        changed();
    }

    // Steps through "nice" zoom levels.
    void zoomStep(int dir, QPointF around = QPointF(-1, -1))
    {
        static const double levels[] = {0.05, 0.1, 0.125, 0.25, 0.33, 0.5, 0.67, 0.75, 1, 1.5, 2, 3, 4, 5, 6, 8, 10, 12, 16, 24, 32, 48, 64};
        double next = m_zoom;
        if (dir > 0) {
            for (double l : levels) if (l > m_zoom * 1.001) { next = l; break; }
        } else {
            for (auto it = std::rbegin(levels); it != std::rend(levels); ++it) if (*it < m_zoom / 1.001) { next = *it; break; }
        }
        setZoom(next, around);
    }

protected:
    void resizeEvent(QResizeEvent*) override
    {
        if (m_fitPending)
            fit();
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.fillRect(rect(), theme::colors().editorBg);
        if (m_image.isNull()) {
            p.setPen(theme::colors().dimText);
            p.drawText(rect(), Qt::AlignCenter, "Can't show this image");
            return;
        }
        const QRectF target = imageRect();

        // Checkerboard behind transparent pixels (fixed size on screen).
        p.save();
        p.setClipRect(target);
        const int cell = 8;
        const QColor a(255, 255, 255, 28), b(0, 0, 0, 28);
        const QRect area = target.toAlignedRect() & rect();
        for (int y = area.top() - area.top() % cell; y < area.bottom() + 1; y += cell)
            for (int x = area.left() - area.left() % cell; x < area.right() + 1; x += cell)
                p.fillRect(x, y, cell, cell, ((x / cell + y / cell) % 2) ? a : b);
        p.restore();

        // Crisp blocks when zoomed in, smooth when zoomed out.
        p.setRenderHint(QPainter::SmoothPixmapTransform, m_zoom < 1);
        p.drawPixmap(target, m_pixmap, QRectF(m_pixmap.rect()));

        // A thin frame, and a pixel grid when very zoomed in.
        if (m_zoom >= 12) {
            p.setPen(QColor(0, 0, 0, 50));
            for (int x = 1; x < m_image.width(); ++x) {
                const double sx = target.left() + x * m_zoom;
                if (sx >= 0 && sx <= width()) p.drawLine(QPointF(sx, std::max(0.0, target.top())), QPointF(sx, std::min<double>(height(), target.bottom())));
            }
            for (int y = 1; y < m_image.height(); ++y) {
                const double sy = target.top() + y * m_zoom;
                if (sy >= 0 && sy <= height()) p.drawLine(QPointF(std::max(0.0, target.left()), sy), QPointF(std::min<double>(width(), target.right()), sy));
            }
        }
        p.setPen(QColor(128, 128, 128, 120));
        p.setBrush(Qt::NoBrush);
        p.drawRect(target.adjusted(-0.5, -0.5, 0.5, 0.5));

        // Pixel under the mouse.
        if (m_mouseInside) {
            const QPointF ip = toImage(m_mouse);
            const int px = int(std::floor(ip.x())), py = int(std::floor(ip.y()));
            if (px >= 0 && py >= 0 && px < m_image.width() && py < m_image.height()) {
                const QColor c = m_image.pixelColor(px, py);
                const QString text = QStringLiteral("%1, %2   %3   alpha %4")
                                         .arg(px).arg(py).arg(c.name(QColor::HexRgb)).arg(c.alpha());
                const QFontMetrics fm = p.fontMetrics();
                const QRect box(6, height() - fm.height() - 10, fm.horizontalAdvance(text) + 30, fm.height() + 4);
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(0, 0, 0, 150));
                p.drawRoundedRect(box, 3, 3);
                p.setBrush(c);
                p.setPen(QColor(255, 255, 255, 120));
                p.drawRect(QRect(box.left() + 6, box.center().y() - 5, 10, 10));
                p.setPen(QColor(255, 255, 255, 220));
                p.drawText(box.adjusted(22, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, text);
            }
        }
    }

    void wheelEvent(QWheelEvent* e) override
    {
        zoomStep(e->angleDelta().y() > 0 ? 1 : -1, e->position());
    }

    void mousePressEvent(QMouseEvent* e) override
    {
        m_dragging = true;
        m_last = e->position();
        setCursor(Qt::ClosedHandCursor);
    }
    void mouseMoveEvent(QMouseEvent* e) override
    {
        m_mouse = e->position();
        m_mouseInside = true;
        if (m_dragging) {
            m_centre -= (e->position() - m_last) / m_zoom;
            m_last = e->position();
            changed();
        } else {
            update();
        }
    }
    void mouseReleaseEvent(QMouseEvent*) override
    {
        m_dragging = false;
        unsetCursor();
    }
    void mouseDoubleClickEvent(QMouseEvent*) override
    {
        // Toggle between fit and 100%.
        if (std::abs(m_zoom - 1) < 1e-6) fit(); else setZoom(1);
    }
    void leaveEvent(QEvent*) override
    {
        m_mouseInside = false;
        update();
    }

private:
    static constexpr double MinZoom = 0.02;

    QRectF imageRect() const
    {
        const QPointF topLeft = QPointF(width() / 2.0, height() / 2.0) - m_centre * m_zoom;
        // Whole screen pixels, so block pixels don't shimmer.
        return QRectF(QPointF(std::round(topLeft.x()), std::round(topLeft.y())), QSizeF(m_image.size()) * m_zoom);
    }
    QPointF toImage(QPointF screen) const
    {
        return (screen - QPointF(width() / 2.0, height() / 2.0)) / m_zoom + m_centre;
    }
    void changed()
    {
        update();
        if (onViewChanged)
            onViewChanged();
    }

    QImage m_image;
    QPixmap m_pixmap;
    double m_zoom = 1;
    QPointF m_centre;          // image point at the middle of the view
    bool m_fitPending = true;
    bool m_dragging = false;
    QPointF m_last, m_mouse;
    bool m_mouseInside = false;
};

// ---------------------------------------------------------------- document

ImageDocument::ImageDocument(const QString& path, QWidget* parent)
    : EditorDocument(parent)
    , m_path(path)
    , m_canvas(new ImageCanvas(this))
    , m_info(new QLabel)
{
    auto* bar = new QToolBar;
    bar->setIconSize(QSize(16, 16));
    auto add = [&](const char* icon, const QString& text, const QKeySequence& key, auto fn) {
        QAction* a = bar->addAction(icons::get(icon), text);
        a->setToolTip(key.isEmpty() ? text : QStringLiteral("%1 (%2)").arg(text, key.toString(QKeySequence::NativeText)));
        if (!key.isEmpty()) {
            a->setShortcut(key);
            a->setShortcutContext(Qt::WidgetWithChildrenShortcut);
            addAction(a);
        }
        connect(a, &QAction::triggered, this, fn);
        return a;
    };
    add("zoom-out", "Zoom out", QKeySequence(), [this] { m_canvas->zoomStep(-1); });
    add("zoom-in", "Zoom in", QKeySequence(), [this] { m_canvas->zoomStep(1); });
    add("fit", "Fit to window", QKeySequence(Qt::CTRL | Qt::Key_0), [this] { m_canvas->fit(); });
    add("actual-size", "Actual size (100%)", QKeySequence(Qt::CTRL | Qt::Key_1), [this] { m_canvas->setZoom(1); });
    bar->addSeparator();
    m_editActions << add("rotate-ccw", "Rotate left 90°", QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_R), [this] { rotate(-90); });
    m_editActions << add("rotate-cw", "Rotate right 90°", QKeySequence(Qt::CTRL | Qt::Key_R), [this] { rotate(90); });
    m_editActions << add("flip-h", "Flip horizontally", QKeySequence(Qt::Key_H), [this] { flip(true); });
    m_editActions << add("flip-v", "Flip vertically", QKeySequence(Qt::Key_V), [this] { flip(false); });
    bar->addSeparator();
    QWidget* spacer = new QWidget;
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    bar->addWidget(spacer);
    m_info->setObjectName("DimLabel");
    m_info->setContentsMargins(0, 0, 8, 0);
    bar->addWidget(m_info);

    m_canvas->onViewChanged = [this] { updateInfo(); };

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(bar);
    layout->addWidget(m_canvas, 1);
    setFocusProxy(m_canvas);
}

void ImageDocument::setFilePath(const QString& path)
{
    m_path = path;
    emit titleChanged();
}

bool ImageDocument::load(QString* error)
{
    QImageReader reader(m_path);
    const QString format = QString::fromLatin1(reader.format()).toLower();
    reader.setAutoTransform(true);
    const QImage image = reader.read();
    if (image.isNull()) {
        if (error) *error = QStringLiteral("Can't open %1: %2").arg(QDir::toNativeSeparators(m_path), reader.errorString());
        return false;
    }
    // Editing an SVG or an animated GIF would flatten it into one bitmap.
    const QString ext = QFileInfo(m_path).suffix().toLower();
    m_editable = ext != "svg" && ext != "svgz" && !(format == "gif" && reader.imageCount() > 1)
                 && QImageWriter::supportedImageFormats().contains(ext.toLatin1());
    for (QAction* a : m_editActions) {
        a->setEnabled(m_editable);
        if (!m_editable)
            a->setToolTip(a->text() + " (not for " + ext.toUpper() + " files)");
    }
    const bool reload = !m_history.empty();
    m_history = {image.convertToFormat(image.hasAlphaChannel() ? QImage::Format_ARGB32 : QImage::Format_RGB32)};
    m_index = m_savedIndex = 0;
    m_canvas->setImage(m_history[0], reload);
    updateInfo();
    rememberDisk();
    emit titleChanged();
    return true;
}

bool ImageDocument::save(QString* error)
{
    return saveAs(m_path, error);
}

bool ImageDocument::saveAs(const QString& newPath, QString* error)
{
    if (!m_editable && newPath == m_path) {
        if (error) *error = "This kind of image can't be edited, so there's nothing to save.";
        return false;
    }
    const QString ext = QFileInfo(newPath).suffix().toLower();
    QSaveFile file(newPath);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) *error = "Can't write " + QDir::toNativeSeparators(newPath);
        return false;
    }
    QImageWriter writer(&file, ext.toLatin1());
    if (ext == "jpg" || ext == "jpeg")
        writer.setQuality(95);
    QImage out = m_history[size_t(m_index)];
    if ((ext == "jpg" || ext == "jpeg" || ext == "bmp") && out.hasAlphaChannel())
        out = out.convertToFormat(QImage::Format_RGB32);
    if (!writer.write(out) || !file.commit()) {
        if (error) *error = QStringLiteral("Can't save %1: %2").arg(QDir::toNativeSeparators(newPath), writer.errorString());
        return false;
    }
    m_path = newPath;
    m_savedIndex = m_index;
    rememberDisk();
    emit titleChanged();
    return true;
}

QString ImageDocument::saveFilter() const
{
    return "PNG image (*.png);;JPEG image (*.jpg *.jpeg);;Bitmap (*.bmp);;All files (*)";
}

void ImageDocument::push(const QImage& image)
{
    m_history.resize(size_t(m_index) + 1);
    if (m_savedIndex > m_index)
        m_savedIndex = -1;   // the saved state was undone and is now gone
    m_history.push_back(image);
    m_index = int(m_history.size()) - 1;
    showCurrent();
}

void ImageDocument::showCurrent()
{
    m_canvas->setImage(m_history[size_t(m_index)], true);
    updateInfo();
    emit titleChanged();
}

void ImageDocument::undo()
{
    if (m_index > 0) {
        --m_index;
        showCurrent();
    }
}

void ImageDocument::redo()
{
    if (m_index + 1 < int(m_history.size())) {
        ++m_index;
        showCurrent();
    }
}

void ImageDocument::rotate(int degrees)
{
    if (!m_editable)
        return;
    QTransform t;
    t.rotate(degrees);
    const bool turnsSize = (degrees / 90) % 2 != 0;
    push(m_history[size_t(m_index)].transformed(t));
    if (turnsSize)
        m_canvas->fit();   // the shape changed; refit so it doesn't jump off-screen
}

void ImageDocument::flip(bool horizontal)
{
    if (!m_editable)
        return;
    push(m_history[size_t(m_index)].mirrored(horizontal, !horizontal));
}

void ImageDocument::zoomStep(int direction)
{
    m_canvas->zoomStep(direction);
}

void ImageDocument::updateInfo()
{
    const QImage& img = m_history.empty() ? QImage() : m_history[size_t(m_index)];
    const qint64 bytes = QFileInfo(m_path).size();
    m_info->setText(QStringLiteral("%1 × %2 px   •   %3   •   %4%%5")
                        .arg(img.width()).arg(img.height())
                        .arg(QLocale().formattedDataSize(bytes, 1))
                        .arg(qRound(m_canvas->zoom() * 100))
                        .arg(m_editable ? QString() : QStringLiteral("   •   view only")));
}

} // namespace lumen
