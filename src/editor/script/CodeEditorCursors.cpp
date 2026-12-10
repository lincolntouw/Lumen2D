// CodeEditor, part 2: multiple cursors (Ctrl+Alt+Up/Down, Ctrl+D), box
// selection (Shift+Alt+drag / arrows) and moving lines (Alt+Up/Down).

#include "CodeEditor.h"

#include "CodeEditorText.h"
#include "EditorSettings.h"

#include <QApplication>
#include <QAbstractItemView>
#include <QClipboard>
#include <QCompleter>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextDocument>

#include <algorithm>
#include <climits>

namespace lumen {

using namespace codetext;

// ------------------------------------------------------- multiple cursors

namespace {

bool sameCursor(const QTextCursor& a, const QTextCursor& b)
{
    return a.position() == b.position() && a.anchor() == b.anchor();
}

} // namespace

// Keys for multiple cursors, box selection and moving lines. True if the key
// was handled (keyPressEvent stops there).
bool CodeEditor::handleCursorKeys(QKeyEvent* e)
{
    const Qt::KeyboardModifiers mods = e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier);
    const bool arrow = e->key() == Qt::Key_Up || e->key() == Qt::Key_Down || e->key() == Qt::Key_Left || e->key() == Qt::Key_Right;
    // Shift+Alt+arrows: box selection, grown from the cursor.
    if (arrow && mods == (Qt::ShiftModifier | Qt::AltModifier)) {
        if (!m_boxActive) {
            const QTextCursor c = textCursor();
            m_boxAnchorBlock = m_boxHeadBlock = c.blockNumber();
            m_boxAnchorCol = m_boxHeadCol = visualColumn(c);
            m_boxActive = true;
        }
        switch (e->key()) {
        case Qt::Key_Up:    m_boxHeadBlock = qMax(0, m_boxHeadBlock - 1); break;
        case Qt::Key_Down:  m_boxHeadBlock = qMin(document()->blockCount() - 1, m_boxHeadBlock + 1); break;
        case Qt::Key_Left:  m_boxHeadCol = qMax(0, m_boxHeadCol - 1); break;
        default:            m_boxHeadCol += 1; break;
        }
        applyBoxSelection();
        return true;
    }
    m_boxActive = false;
    // Alt+Up/Down: move the line(s) the cursor or selection is on.
    if ((e->key() == Qt::Key_Up || e->key() == Qt::Key_Down) && mods == Qt::AltModifier) {
        clearExtraCursors();
        moveLines(e->key() == Qt::Key_Up ? -1 : 1);
        return true;
    }
    if (e->key() == Qt::Key_D && mods == Qt::ControlModifier) {
        selectNextOccurrence(false);
        return true;
    }
    if (e->key() == Qt::Key_L && mods == (Qt::ControlModifier | Qt::ShiftModifier)) {
        selectNextOccurrence(true);
        return true;
    }
    if ((e->key() == Qt::Key_Up || e->key() == Qt::Key_Down) && mods == (Qt::ControlModifier | Qt::AltModifier)) {
        addCursorVertically(e->key() == Qt::Key_Up ? -1 : 1);
        return true;
    }
    if (!m_extraCursors.isEmpty()) {
        m_completer->popup()->hide();   // suggestions are for one cursor
        m_callTip->hide();
        if (e->key() == Qt::Key_Escape) {
            clearExtraCursors();
            return true;
        }
        if (handleMultiCursorKey(e))
            return true;
        clearExtraCursors();   // anything else (undo, Page Up, ...) works on the main cursor
    }

    return false;
}

bool CodeEditor::event(QEvent* e)
{
    // Take these keys before any menu shortcut does.
    if (e->type() == QEvent::ShortcutOverride) {
        auto* k = static_cast<QKeyEvent*>(e);
        const Qt::KeyboardModifiers mods = k->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier);
        const bool claim =
            (k->key() == Qt::Key_D && mods == Qt::ControlModifier)
            || (k->key() == Qt::Key_L && mods == (Qt::ControlModifier | Qt::ShiftModifier))
            || ((k->key() == Qt::Key_Up || k->key() == Qt::Key_Down) && mods == (Qt::ControlModifier | Qt::AltModifier))
            || ((k->key() == Qt::Key_Up || k->key() == Qt::Key_Down) && mods == Qt::AltModifier)
            || (k->key() == Qt::Key_C && mods == (Qt::ControlModifier | Qt::ShiftModifier))
            || ((k->key() == Qt::Key_Up || k->key() == Qt::Key_Down || k->key() == Qt::Key_Left || k->key() == Qt::Key_Right)
                && mods == (Qt::ShiftModifier | Qt::AltModifier))
            || (!m_extraCursors.isEmpty()
                && (k->key() == Qt::Key_Escape || k->matches(QKeySequence::Copy)
                    || k->matches(QKeySequence::Cut) || k->matches(QKeySequence::Paste)));
        if (claim) {
            e->accept();
            return true;
        }
    }
    return QPlainTextEdit::event(e);
}

void CodeEditor::mousePressEvent(QMouseEvent* e)
{
    const Qt::KeyboardModifiers mods = e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier);
    if (e->button() == Qt::LeftButton && mods == (Qt::ShiftModifier | Qt::AltModifier)) {
        // Shift+Alt+drag: box selection from here.
        const QPoint pos = e->position().toPoint();
        m_boxAnchorBlock = m_boxHeadBlock = cursorForPosition(pos).blockNumber();
        m_boxAnchorCol = m_boxHeadCol = columnAtPoint(pos);
        m_boxSelecting = m_boxActive = true;
        applyBoxSelection();
        return;
    }
    m_boxActive = false;
    if (e->button() == Qt::LeftButton && mods == Qt::NoModifier && swatchClicked(e->position().toPoint()))
        return;   // a colour swatch: the picker
    if (e->button() == Qt::LeftButton && (e->modifiers() & Qt::AltModifier)) {
        // Alt+Click: add a cursor here, or remove the one that's already here.
        const QTextCursor clicked = cursorForPosition(e->position().toPoint());
        QList<QTextCursor> cursors{textCursor()};
        cursors += m_extraCursors;
        for (int i = 0; i < cursors.size(); ++i) {
            if (cursors[i].position() == clicked.position()) {
                if (cursors.size() > 1) {
                    cursors.removeAt(i);
                    if (i == 0)
                        cursors.move(cursors.size() - 1, 0);   // newest extra becomes the main one
                    setCursors(cursors);
                }
                return;
            }
        }
        cursors.prepend(clicked);
        setCursors(cursors);
        return;
    }
    if (e->button() == Qt::LeftButton)
        clearExtraCursors();
    QPlainTextEdit::mousePressEvent(e);
}

void CodeEditor::mouseMoveEvent(QMouseEvent* e)
{
    if (m_boxSelecting && (e->buttons() & Qt::LeftButton)) {
        const QPoint pos = e->position().toPoint();
        m_boxHeadBlock = cursorForPosition(pos).blockNumber();
        m_boxHeadCol = columnAtPoint(pos);
        applyBoxSelection();
        return;
    }
    viewport()->setCursor(overSwatch(e->position().toPoint()) ? Qt::PointingHandCursor : Qt::IBeamCursor);
    QPlainTextEdit::mouseMoveEvent(e);
}

void CodeEditor::mouseReleaseEvent(QMouseEvent* e)
{
    if (m_boxSelecting && e->button() == Qt::LeftButton) {
        m_boxSelecting = false;
        return;
    }
    QPlainTextEdit::mouseReleaseEvent(e);
}

void CodeEditor::paintEvent(QPaintEvent* e)
{
    QPlainTextEdit::paintEvent(e);
    paintColorSwatches(e);
    if (m_extraCursors.isEmpty())
        return;
    // Extra carets (QPlainTextEdit only draws the main one).
    QPainter p(viewport());
    const QColor caret = theme::colors().editorText;
    const int width = qMax(1, cursorWidth());
    for (const QTextCursor& c : m_extraCursors) {
        const QRect r = cursorRect(c);
        if (r.intersects(e->rect()))
            p.fillRect(QRect(r.left(), r.top(), width, r.height()), caret);
    }
}

void CodeEditor::setCursors(QList<QTextCursor> cursors)
{
    if (cursors.isEmpty())
        return;
    // Drop duplicates (cursors that ran into each other).
    for (int i = 0; i < cursors.size(); ++i)
        for (int j = cursors.size() - 1; j > i; --j)
            if (sameCursor(cursors[i], cursors[j]) || cursors[i].position() == cursors[j].position())
                cursors.removeAt(j);

    m_extraCursors = cursors.mid(1);
    setTextCursor(cursors.first());
    ensureCursorVisible();
    highlightCurrentLine();
    viewport()->update();
}

void CodeEditor::clearExtraCursors()
{
    if (m_extraCursors.isEmpty())
        return;
    m_extraCursors.clear();
    highlightCurrentLine();
    viewport()->update();
}

void CodeEditor::addCursorVertically(int direction)
{
    QList<QTextCursor> cursors{textCursor()};
    cursors += m_extraCursors;
    // Start from the cursor furthest in that direction.
    QTextCursor edge = cursors.first();
    for (const QTextCursor& c : cursors)
        if ((direction < 0 && c.blockNumber() < edge.blockNumber())
            || (direction > 0 && c.blockNumber() > edge.blockNumber()))
            edge = c;
    const QTextBlock target = direction < 0 ? edge.block().previous() : edge.block().next();
    if (!target.isValid())
        return;
    QTextCursor added(document());
    added.setPosition(target.position() + qMin(edge.positionInBlock(), target.length() - 1));
    cursors.prepend(added);   // the new one is the main cursor, so the view follows it
    setCursors(cursors);
}

void CodeEditor::selectNextOccurrence(bool all)
{
    QTextCursor main = textCursor();
    if (!main.hasSelection()) {
        main.select(QTextCursor::WordUnderCursor);
        if (!main.hasSelection())
            return;
        if (!all) {   // first Ctrl+D just selects the word
            QList<QTextCursor> cursors{main};
            cursors += m_extraCursors;
            setCursors(cursors);
            return;
        }
    }
    const QString needle = main.selectedText();
    if (needle.contains(QChar::ParagraphSeparator))
        return;   // one line at a time
    static const QRegularExpression word(R"(^\w+$)");
    const QTextDocument::FindFlags flags = QTextDocument::FindCaseSensitively
        | (word.match(needle).hasMatch() ? QTextDocument::FindWholeWords : QTextDocument::FindFlags());

    if (all) {
        QList<QTextCursor> cursors{main};
        for (QTextCursor c = document()->find(needle, 0, flags); !c.isNull(); c = document()->find(needle, c, flags))
            if (c.selectionStart() != main.selectionStart())
                cursors << c;
        setCursors(cursors);
        return;
    }

    QList<QTextCursor> cursors{main};
    cursors += m_extraCursors;
    int from = 0;
    for (const QTextCursor& c : cursors)
        from = qMax(from, c.selectionEnd());
    auto alreadySelected = [&](const QTextCursor& f) {
        for (const QTextCursor& c : cursors)
            if (c.selectionStart() == f.selectionStart())
                return true;
        return false;
    };
    QTextCursor found = document()->find(needle, from, flags);
    if (found.isNull() || alreadySelected(found))
        found = document()->find(needle, 0, flags);   // wrap around
    while (!found.isNull() && alreadySelected(found))
        found = document()->find(needle, found, flags);
    if (found.isNull())
        return;   // every match is selected
    cursors.prepend(found);
    setCursors(cursors);
}

bool CodeEditor::handleMultiCursorKey(QKeyEvent* e)
{
    QList<QTextCursor> cursors{textCursor()};
    cursors += m_extraCursors;
    const bool shift = e->modifiers() & Qt::ShiftModifier;
    const bool ctrl = e->modifiers() & Qt::ControlModifier;
    const QTextCursor::MoveMode mode = shift ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor;

    // ---- movement
    QTextCursor::MoveOperation op = QTextCursor::NoMove;
    switch (e->key()) {
    case Qt::Key_Left:  op = ctrl ? QTextCursor::WordLeft : QTextCursor::Left; break;
    case Qt::Key_Right: op = ctrl ? QTextCursor::WordRight : QTextCursor::Right; break;
    case Qt::Key_Up:    op = ctrl ? QTextCursor::NoMove : QTextCursor::Up; break;
    case Qt::Key_Down:  op = ctrl ? QTextCursor::NoMove : QTextCursor::Down; break;
    case Qt::Key_Home:  op = ctrl ? QTextCursor::NoMove : QTextCursor::StartOfLine; break;
    case Qt::Key_End:   op = ctrl ? QTextCursor::NoMove : QTextCursor::EndOfLine; break;
    default: break;
    }
    if (op != QTextCursor::NoMove) {
        for (QTextCursor& c : cursors) {
            if (c.hasSelection() && !shift && (op == QTextCursor::Left || op == QTextCursor::Right)) {
                c.setPosition(op == QTextCursor::Left ? c.selectionStart() : c.selectionEnd());   // collapse
                continue;
            }
            c.movePosition(op, mode);
        }
        setCursors(cursors);
        return true;
    }

    // ---- clipboard
    if (e->matches(QKeySequence::Copy) || e->matches(QKeySequence::Cut)) {
        QList<QTextCursor> sorted = cursors;
        std::sort(sorted.begin(), sorted.end(), [](const QTextCursor& a, const QTextCursor& b) {
            return a.selectionStart() < b.selectionStart();
        });
        QStringList parts;
        for (const QTextCursor& c : sorted)
            if (c.hasSelection())
                parts << c.selectedText().replace(QChar::ParagraphSeparator, '\n');
        if (!parts.isEmpty())
            QGuiApplication::clipboard()->setText(parts.join('\n'));
        if (e->matches(QKeySequence::Cut)) {
            QTextCursor block(document());
            block.beginEditBlock();
            for (QTextCursor& c : cursors)
                c.removeSelectedText();
            block.endEditBlock();
            setCursors(cursors);
        }
        return true;
    }

    // ---- editing
    QStringList pasteLines;
    QString text;
    enum { None, Insert, Paste, Backspace, Delete, Newline } action = None;
    if (e->matches(QKeySequence::Paste)) {
        action = Paste;
        text = QGuiApplication::clipboard()->text();
        pasteLines = text.split('\n');
    } else if (e->key() == Qt::Key_Backspace) {
        action = Backspace;
    } else if (e->key() == Qt::Key_Delete) {
        action = Delete;
    } else if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && !ctrl) {
        action = Newline;
    } else if (e->key() == Qt::Key_Tab && !ctrl) {
        action = Insert;
        text = EditorSettings::instance().indentUnit();
    } else if (!ctrl && !e->text().isEmpty() && e->text().at(0).isPrint()) {
        action = Insert;
        text = e->text();
    }
    if (action == None)
        return false;

    // Paste one clipboard line per cursor when the counts match (after a multi-cursor copy).
    QList<int> order;
    for (int i = 0; i < cursors.size(); ++i)
        order << i;
    std::sort(order.begin(), order.end(), [&](int a, int b) { return cursors[a].selectionStart() < cursors[b].selectionStart(); });
    const bool distribute = action == Paste && pasteLines.size() == cursors.size() && cursors.size() > 1;

    QTextCursor block(document());
    block.beginEditBlock();   // one undo step for all cursors
    for (int n = 0; n < order.size(); ++n) {
        QTextCursor& c = cursors[order[n]];
        switch (action) {
        case Insert:
            c.insertText(text);
            break;
        case Paste:
            c.insertText(distribute ? pasteLines[n] : text);
            break;
        case Backspace:
            if (!c.hasSelection())
                c.movePosition(ctrl ? QTextCursor::PreviousWord : QTextCursor::PreviousCharacter, QTextCursor::KeepAnchor);
            c.removeSelectedText();
            break;
        case Delete:
            if (!c.hasSelection())
                c.movePosition(ctrl ? QTextCursor::NextWord : QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
            c.removeSelectedText();
            break;
        case Newline:
            c.removeSelectedText();
            c.insertText("\n" + leadingWhitespace(c.block().text()));
            break;
        case None:
            break;
        }
    }
    block.endEditBlock();
    setCursors(cursors);
    return true;
}

// ------------------------------------------------------------ box selection

int CodeEditor::columnAtPoint(const QPoint& p) const
{
    const qreal charWidth = QFontMetricsF(font()).horizontalAdvance(' ');
    const qreal x = p.x() - contentOffset().x() - document()->documentMargin();
    return qMax(0, qRound(x / qMax<qreal>(1, charWidth)));
}

// The column on screen (tabs count as indentWidth wide).
int CodeEditor::visualColumn(const QTextCursor& c) const
{
    const QString text = c.block().text().left(c.positionInBlock());
    const int tab = EditorSettings::instance().indentWidth;
    int col = 0;
    for (QChar ch : text)
        col = ch == '\t' ? (col / tab + 1) * tab : col + 1;
    return col;
}

void CodeEditor::applyBoxSelection()
{
    const int tab = EditorSettings::instance().indentWidth;
    // Position in a block at a screen column (clamped to the line's end).
    auto posAt = [&](const QTextBlock& b, int column) {
        const QString text = b.text();
        int col = 0, i = 0;
        for (; i < text.size(); ++i) {
            const int next = text[i] == '\t' ? (col / tab + 1) * tab : col + 1;
            if (next > column)
                break;
            col = next;
        }
        return b.position() + i;
    };
    const int first = qMin(m_boxAnchorBlock, m_boxHeadBlock), last = qMax(m_boxAnchorBlock, m_boxHeadBlock);
    QList<QTextCursor> cursors;
    QTextCursor head;
    for (int n = first; n <= last; ++n) {
        const QTextBlock b = document()->findBlockByNumber(n);
        QTextCursor c(document());
        c.setPosition(posAt(b, m_boxAnchorCol));
        c.setPosition(posAt(b, m_boxHeadCol), QTextCursor::KeepAnchor);
        if (n == m_boxHeadBlock) head = c;
        else cursors << c;
    }
    cursors.prepend(head);   // the head line's cursor is the main one, so the view follows it
    setCursors(cursors);
}

// ------------------------------------------------------------ line moving

void CodeEditor::moveLines(int direction)
{
    QTextCursor c = textCursor();
    QTextBlock first = document()->findBlock(c.selectionStart());
    QTextBlock last = document()->findBlock(c.selectionEnd());
    if (c.hasSelection() && last != first && c.selectionEnd() == last.position())
        last = last.previous();   // a selection ending at a line start doesn't include that line
    const QTextBlock other = direction < 0 ? first.previous() : last.next();
    if (!other.isValid())
        return;

    const int start = first.position();
    const int end = last.position() + last.length() - 1;   // without the last newline
    QTextCursor range(document());
    range.setPosition(start);
    range.setPosition(end, QTextCursor::KeepAnchor);
    const QString lines = range.selectedText().replace(QChar::ParagraphSeparator, '\n');
    const QString otherText = other.text();

    const int anchor = c.anchor(), position = c.position();
    QTextCursor edit(document());
    edit.beginEditBlock();
    if (direction < 0) {
        edit.setPosition(other.position());
        edit.setPosition(end, QTextCursor::KeepAnchor);
        edit.insertText(lines + "\n" + otherText);
    } else {
        edit.setPosition(start);
        edit.setPosition(other.position() + other.length() - 1, QTextCursor::KeepAnchor);
        edit.insertText(otherText + "\n" + lines);
    }
    edit.endEditBlock();

    const int shift = (otherText.size() + 1) * direction;
    c.setPosition(anchor + shift);
    c.setPosition(position + shift, QTextCursor::KeepAnchor);
    setTextCursor(c);
}

} // namespace lumen
