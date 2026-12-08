#include "core/widgets/OutputView.h"

#include "core/Theme.h"

#include <QMouseEvent>
#include <QRegularExpression>
#include <QScrollBar>
#include <QTextBlock>
#include <QTime>

namespace lumen {
namespace {
constexpr const char* LinkScheme = "lumen:";
}

OutputView::OutputView(QWidget* parent)
    : QPlainTextEdit(parent)
{
    setReadOnly(true);
    setMaximumBlockCount(5000);
    setLineWrapMode(QPlainTextEdit::WidgetWidth);
    setMouseTracking(true);
    QFont mono("Consolas");
    mono.setStyleHint(QFont::Monospace);
    mono.setPointSize(9);
    setFont(mono);

    connect(&LogBus::instance(), &LogBus::message, this, &OutputView::appendMessage);
}

void OutputView::appendMessage(LogLevel level, const QString& text)
{
    const theme::Colors& c = theme::colors();
    QColor color;
    switch (level) {
    case LogLevel::Info:    color = c.logInfo; break;
    case LogLevel::Warning: color = c.logWarning; break;
    case LogLevel::Error:   color = c.logError; break;
    case LogLevel::System:  color = c.logSystem; break;
    }

    QString body = text.toHtmlEscaped();
    if (m_links) {
        // "scripts/main.luau:12" -> link. Escaping above doesn't touch these characters.
        static const QRegularExpression location(R"(([A-Za-z0-9_./\\-]+\.luau?):(\d+))");
        body.replace(location, QStringLiteral("<a href=\"%1\\2:\\1\"><span style='color:%2; "
                                              "text-decoration:underline'>\\1:\\2</span></a>")
                                   .arg(LinkScheme, color.name()));
    }
    body.replace('\n', "<br>");

    const QString stamp = QTime::currentTime().toString("HH:mm:ss");
    const QString html = QStringLiteral("<span style='color:%1'>%2</span>&nbsp;&nbsp;"
                                        "<span style='color:%3; white-space:pre-wrap'>%4</span>")
                             .arg(c.logTime.name(), stamp, color.name(), body);

    // Only auto-scroll if the user is already at the bottom.
    QScrollBar* bar = verticalScrollBar();
    const bool atBottom = bar->value() >= bar->maximum() - 4;
    appendHtml(html);
    if (atBottom)
        bar->setValue(bar->maximum());
}

// The href under `pos` (viewport coordinates), or empty.
QString OutputView::linkAt(const QPoint& pos) const
{
    if (!m_links)
        return {};
    QTextCursor cur = cursorForPosition(pos);
    // charFormat() describes the character *before* the cursor, so look at both
    // sides of the nearest position - but only within the line under the mouse.
    const QRect r = cursorRect(cur);
    if (pos.y() < r.top() || pos.y() > r.bottom() + 1)
        return {};
    QString href = cur.charFormat().anchorHref();
    if (href.isEmpty() && !cur.atBlockEnd()) {
        cur.movePosition(QTextCursor::NextCharacter);
        href = cur.charFormat().anchorHref();
    }
    return href.startsWith(LinkScheme) ? href : QString();
}

void OutputView::mouseMoveEvent(QMouseEvent* event)
{
    QPlainTextEdit::mouseMoveEvent(event);
    if (m_links)
        viewport()->setCursor(linkAt(event->position().toPoint()).isEmpty() ? Qt::IBeamCursor
                                                                            : Qt::PointingHandCursor);
}

void OutputView::mouseReleaseEvent(QMouseEvent* event)
{
    QPlainTextEdit::mouseReleaseEvent(event);
    if (event->button() != Qt::LeftButton || textCursor().hasSelection())
        return;   // dragging to select text shouldn't jump anywhere
    const QString href = linkAt(event->position().toPoint());
    if (href.isEmpty())
        return;
    // "lumen:<line>:<path>"
    const QString rest = href.mid(int(qstrlen(LinkScheme)));
    const int colon = rest.indexOf(':');
    if (colon > 0)
        emit locationClicked(rest.mid(colon + 1), rest.left(colon).toInt());
}

} // namespace lumen
