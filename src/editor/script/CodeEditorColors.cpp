// CodeEditor, part 4: colours. Every line that makes a colour gets a little
// swatch after its end (click it to pick a new colour); inside a
// Color.new( / fromRGB( / fromHSV( / fromHex( call a "Pick colour" chip shows
// under the cursor; Ctrl+Shift+C picks the colour at the cursor. The picked
// colour is written back in the same form: Color.new(1, 0.5, 0),
// Color.fromRGB(255, 128, 0), Color.fromHSV(...), "#ff8000".

#include "CodeEditor.h"

#include "CodeEditorText.h"
#include "core/Theme.h"

#include <QColorDialog>
#include <QMouseEvent>
#include <QPainter>
#include <QRegularExpression>
#include <QTextBlock>
#include <QToolButton>

#include <cmath>

namespace lumen {

using namespace codetext;

namespace {

// Rounds to 3 decimals and drops trailing zeros: 0.5, 1, 0.333.
QString shortNumber(double v)
{
    const double r = std::round(v * 1000) / 1000;
    return QString::number(r == 0 ? 0.0 : r, 'f', 3).remove(QRegularExpression("\\.?0+$"));
}

QList<double> numbersIn(const QString& args, bool* allNumbers)
{
    QList<double> out;
    *allNumbers = true;
    for (const QString& part : args.split(',', Qt::KeepEmptyParts)) {
        const QString t = part.trimmed();
        if (t.isEmpty())
            continue;
        bool ok = false;
        const double d = t.toDouble(&ok);
        if (!ok) {
            *allNumbers = false;
            continue;
        }
        out << d;
    }
    return out;
}

QColor fromHexText(const QString& hex)
{
    // Luau's "#aarrggbb" is QColor's too; "#rgb" works as well.
    const QColor c(hex);
    return c;
}

} // namespace

QList<CodeEditor::ColorSpan> CodeEditor::colorsInLine(const QString& line)
{
    QList<ColorSpan> out;
    static const QRegularExpression call(R"(\bColor\s*\.\s*(new|fromRGB|fromHSV|fromHex)\s*\()");
    for (auto it = call.globalMatch(line); it.hasNext();) {
        const QRegularExpressionMatch m = it.next();
        if (inCommentOrString(line.left(int(m.capturedStart()))))
            continue;
        ColorSpan s;
        s.form = m.captured(1);
        s.start = int(m.capturedStart());
        s.argsStart = int(m.capturedEnd());
        // To the matching ")" on this line, or (still being typed) the end of the arguments.
        int depth = 0, i = s.argsStart;
        for (; i < line.size(); ++i) {
            const QChar c = line[i];
            if (c == '(') ++depth;
            else if (c == ')') { if (depth == 0) break; --depth; }
        }
        if (i < line.size()) {
            s.argsEnd = i;
            s.end = i + 1;
            s.closed = true;
        } else {
            static const QRegularExpression argChars(R"(^[0-9.,\s"'#A-Za-z_-]*)");
            const int n = int(argChars.match(line.mid(s.argsStart)).capturedLength());
            s.argsEnd = s.end = s.argsStart + n;
        }
        const QString args = line.mid(s.argsStart, s.argsEnd - s.argsStart);
        if (s.form == "fromHex") {
            static const QRegularExpression str(R"(^\s*["']([^"']*)["']\s*$)");
            const auto sm = str.match(args);
            if (sm.hasMatch()) {
                s.color = fromHexText(sm.captured(1).trimmed());
                s.parsed = s.color.isValid();
            }
        } else {
            bool all = false;
            const QList<double> v = numbersIn(args, &all);
            if (all && (v.size() == 3 || v.size() == 4)) {
                const double a = v.size() == 4 ? v[3] : (s.form == "fromRGB" ? 255 : 1);
                if (s.form == "new")
                    s.color = QColor::fromRgbF(float(std::clamp(v[0], 0.0, 1.0)), float(std::clamp(v[1], 0.0, 1.0)),
                                               float(std::clamp(v[2], 0.0, 1.0)), float(std::clamp(a, 0.0, 1.0)));
                else if (s.form == "fromRGB")
                    s.color = QColor(std::clamp(int(std::lround(v[0])), 0, 255), std::clamp(int(std::lround(v[1])), 0, 255),
                                     std::clamp(int(std::lround(v[2])), 0, 255),
                                     std::clamp(int(std::lround(v.size() == 4 ? v[3] : 255.0)), 0, 255));
                else   // fromHSV: hue wraps around
                    s.color = QColor::fromHsvF(float(v[0] - std::floor(v[0])), float(std::clamp(v[1], 0.0, 1.0)),
                                               float(std::clamp(v[2], 0.0, 1.0)), float(std::clamp(a, 0.0, 1.0)));
                s.parsed = true;
            }
        }
        out << s;
    }
    // "#rrggbb" strings anywhere else: entity.color = "#ff8800", { color = "#fff" }.
    static const QRegularExpression hex(R"((["'])(#(?:[0-9a-fA-F]{3}|[0-9a-fA-F]{6}|[0-9a-fA-F]{8}))\1)");
    for (auto it = hex.globalMatch(line); it.hasNext();) {
        const QRegularExpressionMatch m = it.next();
        const int start = int(m.capturedStart());
        bool insideCall = false;
        for (const ColorSpan& s : out)
            if (start >= s.start && start < s.end)
                insideCall = true;
        if (insideCall || inCommentOrString(line.left(start)))
            continue;
        ColorSpan s;
        s.form = "hex";
        s.start = start;
        s.end = int(m.capturedEnd());
        s.argsStart = start + 1;   // inside the quotes
        s.argsEnd = s.end - 1;
        s.closed = true;
        s.color = fromHexText(m.captured(2));
        s.parsed = s.color.isValid();
        out << s;
    }
    std::sort(out.begin(), out.end(), [](const ColorSpan& a, const ColorSpan& b) { return a.start < b.start; });
    return out;
}

QString CodeEditor::colorText(const ColorSpan& s, const QColor& c)
{
    const bool alpha = c.alpha() < 255;
    if (s.form == "hex")
        return c.name(alpha ? QColor::HexArgb : QColor::HexRgb);
    QString args;
    if (s.form == "new") {
        args = QStringLiteral("%1, %2, %3").arg(shortNumber(c.redF()), shortNumber(c.greenF()), shortNumber(c.blueF()));
        if (alpha) args += ", " + shortNumber(c.alphaF());
    } else if (s.form == "fromRGB") {
        args = QStringLiteral("%1, %2, %3").arg(c.red()).arg(c.green()).arg(c.blue());
        if (alpha) args += QStringLiteral(", %1").arg(c.alpha());
    } else if (s.form == "fromHSV") {
        const double h = std::max(0.0, double(c.hsvHueF()));   // -1 for greys
        args = QStringLiteral("%1, %2, %3").arg(shortNumber(h), shortNumber(c.hsvSaturationF()), shortNumber(c.valueF()));
        if (alpha) args += ", " + shortNumber(c.alphaF());
    } else {   // fromHex
        args = "\"" + c.name(alpha ? QColor::HexArgb : QColor::HexRgb) + "\"";
    }
    return QStringLiteral("Color.%1(%2)").arg(s.form, args);
}

bool CodeEditor::colorSpanAtCursor(ColorSpan* out) const
{
    const QTextCursor c = textCursor();
    const int col = c.positionInBlock();
    for (const ColorSpan& s : colorsInLine(c.block().text()))
        if (col >= s.argsStart && col <= std::max(s.argsEnd, s.argsStart)) {
            *out = s;
            return true;
        }
    return false;
}

bool CodeEditor::replaceColorAtCursor(const QColor& color)
{
    ColorSpan s;
    if (!color.isValid() || !colorSpanAtCursor(&s))
        return false;
    replaceColorSpan(textCursor().block().blockNumber(), s, color);
    return true;
}

void CodeEditor::replaceColorSpan(int blockNumber, const ColorSpan& s, const QColor& color)
{
    const QTextBlock block = document()->findBlockByNumber(blockNumber);
    if (!block.isValid())
        return;
    QTextCursor c(block);
    c.setPosition(block.position() + s.start);
    // Unclosed (still typing): replace up to where the arguments stop.
    c.setPosition(block.position() + s.end, QTextCursor::KeepAnchor);
    QString text = colorText(s, color);
    if (s.form == "hex")   // only what's inside the quotes
    {
        c.setPosition(block.position() + s.argsStart);
        c.setPosition(block.position() + s.argsEnd, QTextCursor::KeepAnchor);
    }
    c.beginEditBlock();
    c.insertText(text);
    c.endEditBlock();
    setTextCursor(c);
    viewport()->update();
}

void CodeEditor::pickColor()
{
    ColorSpan s;
    if (!m_luau || !colorSpanAtCursor(&s))
        return;
    pickColorFor(textCursor().block().blockNumber(), s);
}

void CodeEditor::pickColorFor(int blockNumber, const ColorSpan& s)
{
    m_colorChip->hide();
    const QColor start = s.parsed ? s.color : QColor(Qt::white);
    QColorDialog dialog(start, this);
    dialog.setWindowTitle(QStringLiteral("Pick a colour  (%1)").arg(s.form == "hex" ? QStringLiteral("\"#hex\"")
                                                                                    : "Color." + s.form));
    dialog.setOption(QColorDialog::ShowAlphaChannel);
    const QString before = document()->findBlockByNumber(blockNumber).text();
    if (dialog.exec() != QDialog::Accepted)
        return;
    // Find the span again: the line may have changed while the dialog was open.
    const QTextBlock block = document()->findBlockByNumber(blockNumber);
    if (!block.isValid() || block.text() != before)
        return;
    replaceColorSpan(blockNumber, s, dialog.selectedColor());
}

void CodeEditor::updateColorChip()
{
    ColorSpan s;
    if (!m_luau || textCursor().hasSelection() || !colorSpanAtCursor(&s) || s.form == "hex") {
        m_colorChip->hide();
        return;
    }
    QPixmap swatch(14, 14);
    swatch.fill(s.parsed ? s.color : QColor(Qt::white));
    {
        QPainter p(&swatch);
        p.setPen(theme::colors().border);
        p.drawRect(0, 0, 13, 13);
    }
    m_colorChip->setIcon(QIcon(swatch));
    m_colorChip->adjustSize();
    const QRect r = cursorRect();
    QPoint pos(r.left(), r.bottom() + 4);
    if (pos.y() + m_colorChip->height() > viewport()->height())
        pos.setY(r.top() - m_colorChip->height() - 4);
    m_colorChip->move(pos);
    m_colorChip->show();
    m_colorChip->raise();
}

void CodeEditor::setupColorPicking()
{
    m_colorChip = new QToolButton(viewport());
    m_colorChip->setObjectName("ColorChip");
    m_colorChip->setText("Pick colour...  Ctrl+Shift+C");
    m_colorChip->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_colorChip->setCursor(Qt::PointingHandCursor);
    m_colorChip->setFocusPolicy(Qt::NoFocus);
    m_colorChip->setAutoRaise(false);
    m_colorChip->hide();
    connect(m_colorChip, &QToolButton::clicked, this, &CodeEditor::pickColor);
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, &CodeEditor::updateColorChip);
    connect(this, &QPlainTextEdit::textChanged, this, &CodeEditor::updateColorChip);
}

void CodeEditor::paintColorSwatches(QPaintEvent* e)
{
    m_swatches.clear();
    if (!m_luau)
        return;
    QPainter p(viewport());
    p.setRenderHint(QPainter::Antialiasing);
    const QColor border = theme::colors().dimText;
    const int vh = viewport()->height();
    for (QTextBlock block = firstVisibleBlock(); block.isValid(); block = block.next()) {
        const QRectF geo = blockBoundingGeometry(block).translated(contentOffset());
        if (geo.top() > vh)
            break;
        if (!block.isVisible())
            continue;
        const QList<ColorSpan> spans = colorsInLine(block.text());
        if (spans.isEmpty())
            continue;
        QTextCursor end(block);
        end.movePosition(QTextCursor::EndOfBlock);
        const QRect lineEnd = cursorRect(end);
        const int size = std::max(8, lineEnd.height() - 6);
        int x = lineEnd.right() + 10;
        for (int i = 0; i < spans.size(); ++i) {
            const ColorSpan& s = spans[i];
            if (!s.parsed)
                continue;
            const QRect r(x, lineEnd.top() + (lineEnd.height() - size) / 2, size, size);
            x += size + 4;
            if (!r.intersects(e->rect()))
                continue;
            if (s.color.alpha() < 255) {   // a checkerboard shows through
                p.fillRect(r, Qt::white);
                const int h = size / 2;
                p.fillRect(QRect(r.left(), r.top(), h, h), QColor(200, 200, 200));
                p.fillRect(QRect(r.left() + h, r.top() + h, size - h, size - h), QColor(200, 200, 200));
            }
            p.setPen(QPen(border, 1));
            p.setBrush(s.color);
            p.drawRoundedRect(QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5), 2, 2);
            m_swatches.push_back({r, block.blockNumber(), s});
        }
    }
}

bool CodeEditor::swatchClicked(const QPoint& viewportPos)
{
    for (const Swatch& sw : m_swatches)
        if (sw.rect.adjusted(-2, -2, 2, 2).contains(viewportPos)) {
            pickColorFor(sw.block, sw.span);
            return true;
        }
    return false;
}

bool CodeEditor::overSwatch(const QPoint& viewportPos) const
{
    for (const Swatch& sw : m_swatches)
        if (sw.rect.adjusted(-2, -2, 2, 2).contains(viewportPos))
            return true;
    return false;
}

} // namespace lumen
