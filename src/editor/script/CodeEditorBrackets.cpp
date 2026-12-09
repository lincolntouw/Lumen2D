// CodeEditor, part 3: auto-closing brackets and quotes, and highlighting the
// bracket that matches the one at the cursor.

#include "CodeEditor.h"

#include "CodeEditorText.h"
#include "EditorSettings.h"

#include <QApplication>
#include <QAbstractItemView>
#include <QClipboard>
#include <QCompleter>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextDocument>

#include <algorithm>
#include <climits>

namespace lumen {

using namespace codetext;

// ------------------------------------------------------------ brackets

namespace {
QChar closerFor(QChar c)
{
    switch (c.unicode()) {
    case '(': return ')';
    case '[': return ']';
    case '{': return '}';
    case '"': return '"';
    case '\'': return '\'';
    case '`': return '`';
    default: return QChar();
    }
}
} // namespace

bool CodeEditor::handleAutoClose(QKeyEvent* e)
{
    if (!m_luau || !EditorSettings::instance().autoClose)
        return false;
    if (e->modifiers() & (Qt::ControlModifier | Qt::AltModifier))
        return false;
    QTextCursor c = textCursor();
    const int pos = c.position();
    const QChar prev = pos > 0 ? document()->characterAt(pos - 1) : QChar();
    const QChar next = document()->characterAt(pos);
    const QString lineBefore = c.block().text().left(c.positionInBlock());

    // Backspace inside an empty pair, like (|), removes both.
    if (e->key() == Qt::Key_Backspace) {
        if (c.hasSelection() || prev.isNull() || closerFor(prev).isNull() || closerFor(prev) != next)
            return false;
        c.beginEditBlock();
        c.deletePreviousChar();
        c.deleteChar();
        c.endEditBlock();
        setTextCursor(c);
        return true;
    }

    const QString typed = e->text();
    if (typed.size() != 1)
        return false;
    const QChar ch = typed[0];
    const bool quote = ch == '"' || ch == '\'' || ch == '`';
    const bool closer = ch == ')' || ch == ']' || ch == '}';

    // Typing the closer that's already next just steps over it.
    if (!c.hasSelection() && next == ch && (closer || (quote && inCommentOrString(lineBefore)))) {
        c.movePosition(QTextCursor::NextCharacter);
        setTextCursor(c);
        return true;
    }

    const QChar close = closerFor(ch);
    if (close.isNull())
        return false;

    // With a selection on one line: wrap it.
    if (c.hasSelection()) {
        const QString sel = c.selectedText();
        if (sel.contains(QChar::ParagraphSeparator))
            return false;
        const int start = c.selectionStart();
        c.insertText(QString(ch) + sel + close);
        c.setPosition(start + 1);
        c.setPosition(start + 1 + int(sel.size()), QTextCursor::KeepAnchor);
        setTextCursor(c);
        return true;
    }

    if (inCommentOrString(lineBefore))
        return false;   // just type it
    if (quote && (isIdentChar(prev) || prev == ch))
        return false;   // don't pair after a word (it's probably an apostrophe)
    const bool roomAfter = next.isNull() || next.isSpace() || next == ')' || next == ']' || next == '}'
                           || next == ',' || next == ';' || (!quote && (next == '"' || next == '\''));
    if (!roomAfter)
        return false;

    c.insertText(QString(ch) + close);
    c.movePosition(QTextCursor::PreviousCharacter);
    setTextCursor(c);
    m_completer->popup()->hide();
    if (ch == '(')
        updateCallTip();
    return true;
}

// The bracket next to the main cursor and its partner, highlighted.
QList<QTextEdit::ExtraSelection> CodeEditor::bracketMatch() const
{
    const QTextCursor cur = textCursor();
    if (cur.hasSelection() || !m_extraCursors.isEmpty())
        return {};
    auto partnerOf = [](QChar c, QChar* partner, int* dir) {
        switch (c.unicode()) {
        case '(': *partner = ')'; *dir = 1; return true;
        case '[': *partner = ']'; *dir = 1; return true;
        case '{': *partner = '}'; *dir = 1; return true;
        case ')': *partner = '('; *dir = -1; return true;
        case ']': *partner = '['; *dir = -1; return true;
        case '}': *partner = '{'; *dir = -1; return true;
        default: return false;
        }
    };
    const QTextDocument* doc = document();
    int at = -1;
    QChar partner;
    int dir = 0;
    const int pos = cur.position();
    if (partnerOf(doc->characterAt(pos), &partner, &dir)) at = pos;                       // bracket after the cursor
    else if (pos > 0 && partnerOf(doc->characterAt(pos - 1), &partner, &dir)) at = pos - 1; // or before it
    if (at < 0)
        return {};

    const QChar self = doc->characterAt(at);
    const int limit = doc->characterCount();
    int depth = 0, match = -1;
    for (int i = at + dir, steps = 0; i >= 0 && i < limit && steps < 100000; i += dir, ++steps) {
        const QChar ch = doc->characterAt(i);
        if (ch == self) ++depth;
        else if (ch == partner) {
            if (depth == 0) { match = i; break; }
            --depth;
        }
    }

    const theme::Colors& tc = theme::colors();
    QList<QTextEdit::ExtraSelection> out;
    auto mark = [&](int p, bool ok) {
        QTextEdit::ExtraSelection s;
        QColor bg = ok ? tc.accent : tc.logError;
        bg.setAlpha(ok ? 70 : 90);
        s.format.setBackground(bg);
        s.cursor = QTextCursor(const_cast<QTextDocument*>(doc));
        s.cursor.setPosition(p);
        s.cursor.setPosition(p + 1, QTextCursor::KeepAnchor);
        out << s;
    };
    mark(at, match >= 0);
    if (match >= 0)
        mark(match, true);
    return out;
}

} // namespace lumen
