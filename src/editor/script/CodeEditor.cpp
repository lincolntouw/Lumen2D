#include "CodeEditor.h"

#include "ApiDatabase.h"
#include "EditorSettings.h"
#include "ScriptAnalyzer.h"

#include "core/Theme.h"

#include <QAbstractItemView>
#include <QClipboard>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QTextDocument>
#include <QCompleter>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QRegularExpression>
#include <QScreen>
#include <QScrollBar>
#include <QStandardItemModel>
#include <QStyledItemDelegate>
#include <QTextBlock>
#include <QTimer>
#include <QToolTip>
#include <QWheelEvent>

#include <algorithm>
#include <climits>

namespace lumen {

namespace {

// The gutter widget; it just asks the editor to paint it.
class LineNumberArea : public QWidget
{
public:
    explicit LineNumberArea(CodeEditor* editor) : QWidget(editor), m_editor(editor) {}
    QSize sizeHint() const override { return {m_editor->lineNumberAreaWidth(), 0}; }

protected:
    void paintEvent(QPaintEvent* e) override { m_editor->paintLineNumbers(e); }

private:
    CodeEditor* m_editor;
};

QString leadingWhitespace(const QString& s)
{
    int i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t'))
        ++i;
    return s.left(i);
}

// Lines after which the next line should be indented one level deeper.
bool opensBlock(QString line)
{
    const int comment = int(line.indexOf("--"));
    if (comment >= 0)
        line = line.left(comment);
    line = line.trimmed();
    static const QRegularExpression re(
        R"((\bthen|\bdo|\belse|\brepeat|[{(\[])$|\bfunction\b[^)]*\)$)");
    return re.match(line).hasMatch();
}

// Rough check whether the cursor is inside a comment or string on this line,
// where autocomplete would just get in the way.
bool inCommentOrString(const QString& lineBeforeCursor)
{
    QChar quote;
    for (int i = 0; i < lineBeforeCursor.size(); ++i) {
        const QChar c = lineBeforeCursor[i];
        if (!quote.isNull()) {
            if (c == '\\') ++i;
            else if (c == quote) quote = QChar();
        } else if (c == '"' || c == '\'' || c == '`') {
            quote = c;
        } else if (c == '-' && lineBeforeCursor.mid(i, 2) == "--") {
            return true;
        }
    }
    return !quote.isNull();
}

bool isIdentChar(QChar c) { return c.isLetterOrNumber() || c == '_'; }

// ---- suggestion list ----

enum CompletionRole {
    KindRole = Qt::UserRole + 1,   // ApiEntry::Kind
    DetailRole,                    // "(x: number) -> Entity", shown dim on the right
    SignatureRole,                 // full signature for the doc panel
    DocRole,
};

// Letter + colour of the little badge in front of each suggestion.
std::pair<QChar, QColor> badgeFor(int kind)
{
    const theme::Colors& c = theme::colors();
    switch (kind) {
    case ApiEntry::Function: return {'f', c.synFunction};
    case ApiEntry::Method:   return {'m', c.synFunction};
    case ApiEntry::Property: return {'p', c.accent};
    case ApiEntry::Field:    return {'p', c.accent};
    case ApiEntry::Library:  return {'L', c.synBuiltin};
    case ApiEntry::Class:    return {'C', c.synNumber};
    case ApiEntry::Keyword:  return {'k', c.synKeyword};
    default:                 return {'v', c.dimText};
    }
}

class CompletionDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        QSize s = QStyledItemDelegate::sizeHint(option, index);
        s.setHeight(qMax(s.height(), option.fontMetrics.height() + 6));
        return s;
    }

    void paint(QPainter* p, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        const theme::Colors& c = theme::colors();
        const bool selected = option.state & QStyle::State_Selected;
        p->save();
        p->fillRect(option.rect, selected ? c.accent : c.base);

        // badge
        const auto [letter, color] = badgeFor(index.data(KindRole).toInt());
        const int h = option.rect.height();
        const QRect badge(option.rect.left() + 4, option.rect.top() + (h - 14) / 2, 14, 14);
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(Qt::NoPen);
        p->setBrush(selected ? QColor(255, 255, 255, 60) : QColor(color.red(), color.green(), color.blue(), 50));
        p->drawRoundedRect(badge, 3, 3);
        QFont small = option.font;
        small.setBold(true);
        small.setPointSizeF(option.font.pointSizeF() * 0.8);
        p->setFont(small);
        p->setPen(selected ? QColor(Qt::white) : color);
        p->drawText(badge, Qt::AlignCenter, QString(letter));

        // name
        p->setFont(option.font);
        const QString name = index.data(Qt::DisplayRole).toString();
        const QRect textRect = option.rect.adjusted(24, 0, -6, 0);
        p->setPen(selected ? QColor(Qt::white) : c.text);
        p->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, name);

        // detail, right-aligned and dim
        const int nameWidth = option.fontMetrics.horizontalAdvance(name) + 16;
        const QRect detailRect = textRect.adjusted(nameWidth, 0, 0, 0);
        if (detailRect.width() > 20) {
            const QString detail = option.fontMetrics.elidedText(
                index.data(DetailRole).toString(), Qt::ElideRight, detailRect.width());
            p->setPen(selected ? QColor(255, 255, 255, 190) : c.dimText);
            p->drawText(detailRect, Qt::AlignVCenter | Qt::AlignRight, detail);
        }
        p->restore();
    }
};

// A small floating panel (doc panel / call tip). Styled by QLabel#InfoPopup in core/Theme.cpp.
QLabel* makeInfoPopup(QWidget* parent)
{
    auto* label = new QLabel(parent, Qt::ToolTip | Qt::FramelessWindowHint);
    label->setObjectName("InfoPopup");
    label->setAttribute(Qt::WA_ShowWithoutActivating);
    label->setTextFormat(Qt::RichText);
    label->setWordWrap(true);
    label->setMaximumWidth(420);
    label->hide();
    return label;
}

QString htmlFor(const ApiEntry& e, int boldParam = -1)
{
    QString sig;
    if (e.isCallable() && boldParam >= 0) {
        // Bold the parameter being typed.
        const QStringList params = ApiDatabase::splitTopLevel(e.params);
        QStringList out;
        for (int i = 0; i < params.size(); ++i) {
            const QString p = params[i].toHtmlEscaped();
            const bool variadic = params[i].startsWith("...");
            out << ((i == boldParam || (variadic && boldParam >= i)) ? "<b><u>" + p + "</u></b>" : p);
        }
        const QString prefix = e.owner.isEmpty() ? QString()
                             : e.owner + (e.kind == ApiEntry::Method ? ":" : ".");
        sig = prefix.toHtmlEscaped() + "<b>" + e.name.toHtmlEscaped() + "</b>(" + out.join(", ") + ")";
        if (!e.returns.isEmpty() && e.returns != "()")
            sig += " -&gt; " + e.returns.toHtmlEscaped();
    } else {
        sig = e.signature().toHtmlEscaped();
    }
    QString html = "<span style='font-family:Consolas'>" + sig + "</span>";
    if (!e.doc.isEmpty())
        html += "<br><span>" + e.doc.toHtmlEscaped().replace('\n', "<br>") + "</span>";
    return html;
}

} // namespace

CodeEditor::CodeEditor(QWidget* parent)
    : QPlainTextEdit(parent)
    , m_lineNumbers(new LineNumberArea(this))
    , m_completer(new QCompleter(this))
    , m_completionModel(new QStandardItemModel(this))
    , m_docPopup(makeInfoPopup(this))
    , m_callTip(makeInfoPopup(this))
    , m_checkTimer(new QTimer(this))
{
    m_checkTimer->setSingleShot(true);
    m_checkTimer->setInterval(450);
    connect(m_checkTimer, &QTimer::timeout, this, &CodeEditor::runTypeCheck);
    connect(this, &QPlainTextEdit::textChanged, m_checkTimer, qOverload<>(&QTimer::start));
    m_completer->setModel(m_completionModel);
    m_completer->setWidget(this);
    m_completer->setCompletionMode(QCompleter::PopupCompletion);
    m_completer->setCaseSensitivity(Qt::CaseInsensitive);
    m_completer->setFilterMode(Qt::MatchStartsWith);
    m_completer->setMaxVisibleItems(12);
    QAbstractItemView* popup = m_completer->popup();
    popup->setObjectName("CompleterPopup");   // styled in core/Theme.cpp
    popup->setItemDelegate(new CompletionDelegate(popup));
    popup->installEventFilter(this);          // hide the doc panel with the list
    connect(m_completer, qOverload<const QString&>(&QCompleter::activated),
            this, &CodeEditor::insertCompletion);
    connect(m_completer, qOverload<const QModelIndex&>(&QCompleter::highlighted),
            this, &CodeEditor::showDocFor);
    m_callTip->setWordWrap(false);
    setMouseTracking(true);

    connect(this, &QPlainTextEdit::blockCountChanged, this, &CodeEditor::updateLineNumberAreaWidth);
    connect(this, &QPlainTextEdit::updateRequest, this, &CodeEditor::updateLineNumberArea);
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, &CodeEditor::highlightCurrentLine);
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this] {
        if (m_callTip->isVisible()) updateCallTip();
    });
    connect(document(), &QTextDocument::contentsChange, this, [this](int, int removed, int added) {
        if (m_errorBlock >= 0 && (removed || added))
            markErrorLine(0);   // the error may be fixed now
    });
    connect(document(), &QTextDocument::contentsChanged, this, [this] {
        if (!m_extraCursors.isEmpty()) viewport()->update();   // extra carets move with the text
    });
    connect(&EditorSettings::instance(), &EditorSettings::changed, this, &CodeEditor::applySettings);

    applySettings();
}

void CodeEditor::applySettings()
{
    const EditorSettings& s = EditorSettings::instance();
    QFont mono("Consolas");
    mono.setStyleHint(QFont::Monospace);
    mono.setPointSize(s.fontSize);
    setFont(mono);
    setTabStopDistance(fontMetrics().horizontalAdvance(' ') * s.indentWidth);
    setLineWrapMode(s.wordWrap ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
    if (!s.autocomplete)
        m_completer->popup()->hide();
    updateLineNumberAreaWidth();
    highlightCurrentLine();
    m_checkTimer->start(0);   // the type-check mode may have changed
}

// ------------------------------------------------------------ line numbers

int CodeEditor::lineNumberAreaWidth() const
{
    int digits = 1;
    for (int max = qMax(1, blockCount()); max >= 10; max /= 10)
        ++digits;
    return 18 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * qMax(3, digits);
}

void CodeEditor::updateLineNumberAreaWidth()
{
    setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
}

void CodeEditor::updateLineNumberArea(const QRect& rect, int dy)
{
    if (dy)
        m_lineNumbers->scroll(0, dy);
    else
        m_lineNumbers->update(0, rect.y(), m_lineNumbers->width(), rect.height());
    if (rect.contains(viewport()->rect()))
        updateLineNumberAreaWidth();
}

void CodeEditor::resizeEvent(QResizeEvent* e)
{
    QPlainTextEdit::resizeEvent(e);
    const QRect cr = contentsRect();
    m_lineNumbers->setGeometry(QRect(cr.left(), cr.top(), lineNumberAreaWidth(), cr.height()));
}

void CodeEditor::paintLineNumbers(QPaintEvent* event)
{
    const theme::Colors& c = theme::colors();
    QPainter p(m_lineNumbers);
    p.fillRect(event->rect(), c.editorBg);
    p.setFont(font());

    const int currentLine = textCursor().blockNumber();
    QTextBlock block = firstVisibleBlock();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            QColor pen = block.blockNumber() == currentLine ? c.gutterCurrent : c.gutterText;
            for (const Diagnostic& d : m_diagnostics)
                if (d.line == block.blockNumber()) {
                    pen = d.severity == Diagnostic::Error ? c.logError : c.logWarning;
                    if (d.severity == Diagnostic::Error) break;
                }
            p.setPen(pen);
            p.drawText(0, top, m_lineNumbers->width() - 10, fontMetrics().height(),
                       Qt::AlignRight, QString::number(block.blockNumber() + 1));
        }
        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
    }
}

void CodeEditor::highlightCurrentLine()
{
    QTextEdit::ExtraSelection sel;
    sel.format.setBackground(theme::colors().currentLine);
    sel.format.setProperty(QTextFormat::FullWidthSelection, true);
    sel.cursor = textCursor();
    sel.cursor.clearSelection();
    QList<QTextEdit::ExtraSelection> selections{sel};

    for (const QTextCursor& extra : m_extraCursors) {
        if (!extra.hasSelection())
            continue;
        QTextEdit::ExtraSelection sel2;
        sel2.format.setBackground(theme::colors().editorSelection);
        sel2.cursor = extra;
        selections << sel2;
    }

    if (m_errorBlock >= 0) {
        QTextEdit::ExtraSelection err;
        QColor tint = theme::colors().logError;
        tint.setAlpha(60);
        err.format.setBackground(tint);
        err.format.setProperty(QTextFormat::FullWidthSelection, true);
        err.cursor = QTextCursor(document()->findBlockByNumber(m_errorBlock));
        selections << err;
    }

    const theme::Colors& tc = theme::colors();
    for (int i = 0; i < m_diagnosticRanges.size() && i < m_diagnostics.size(); ++i) {
        QTextEdit::ExtraSelection squiggle;
        squiggle.format.setUnderlineStyle(QTextCharFormat::WaveUnderline);
        squiggle.format.setUnderlineColor(m_diagnostics[i].severity == Diagnostic::Error ? tc.logError : tc.logWarning);
        squiggle.cursor = m_diagnosticRanges[i];
        selections << squiggle;
    }
    setExtraSelections(selections);
    m_lineNumbers->update();
}

// ------------------------------------------------------------- keyboard

void CodeEditor::keyPressEvent(QKeyEvent* e)
{
    const Qt::KeyboardModifiers mods = e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier);
    if (e->key() == Qt::Key_D && mods == Qt::ControlModifier) {
        selectNextOccurrence(false);
        return;
    }
    if (e->key() == Qt::Key_L && mods == (Qt::ControlModifier | Qt::ShiftModifier)) {
        selectNextOccurrence(true);
        return;
    }
    if ((e->key() == Qt::Key_Up || e->key() == Qt::Key_Down) && mods == (Qt::ControlModifier | Qt::AltModifier)) {
        addCursorVertically(e->key() == Qt::Key_Up ? -1 : 1);
        return;
    }
    if (!m_extraCursors.isEmpty()) {
        m_completer->popup()->hide();   // suggestions are for one cursor
        m_callTip->hide();
        if (e->key() == Qt::Key_Escape) {
            clearExtraCursors();
            return;
        }
        if (handleMultiCursorKey(e))
            return;
        clearExtraCursors();   // anything else (undo, Page Up, ...) works on the main cursor
    }

    // While the suggestion list is open, these keys belong to it.
    if (m_completer->popup()->isVisible()) {
        switch (e->key()) {
        case Qt::Key_Enter:
        case Qt::Key_Return:
        case Qt::Key_Escape:
        case Qt::Key_Tab:
        case Qt::Key_Backtab:
            e->ignore();
            return;
        default:
            break;
        }
    }

    if (e->key() == Qt::Key_Space && (e->modifiers() & Qt::ControlModifier)) {
        showCompletions();
        return;
    }
    if (e->key() == Qt::Key_Escape && m_callTip->isVisible()) {
        m_callTip->hide();
        return;
    }

    const EditorSettings& s = EditorSettings::instance();
    const bool multiLineSelection = textCursor().hasSelection()
        && textCursor().selectedText().contains(QChar::ParagraphSeparator);

    switch (e->key()) {
    case Qt::Key_Tab:
        if (multiLineSelection)
            indentSelection(false);
        else if (s.useTabs)
            insertPlainText("\t");
        else
            insertPlainText(QString(s.indentWidth - textCursor().positionInBlock() % s.indentWidth, ' '));
        return;
    case Qt::Key_Backtab:
        indentSelection(true);
        return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (!(e->modifiers() & Qt::ShiftModifier)) {
            insertNewlineWithIndent();
            return;
        }
        break;
    default:
        break;
    }

    QPlainTextEdit::keyPressEvent(e);

    const QString typedText = e->text();
    if (typedText == "(" || typedText == "," || typedText == ")")
        updateCallTip();

    // Decide whether to (re)open the suggestion list.
    if (!s.autocomplete)
        return;
    const QString typed = e->text();
    const bool typedWordChar = !typed.isEmpty() && (isIdentChar(typed.back()) || typed.back() == '.' || typed.back() == ':');
    if (typedWordChar && !(e->modifiers() & Qt::ControlModifier))
        updateCompletions(false);
    else if (e->key() == Qt::Key_Backspace && m_completer->popup()->isVisible())
        updateCompletions(false);
    else if (!typed.isEmpty())
        m_completer->popup()->hide();
}

void CodeEditor::wheelEvent(QWheelEvent* e)
{
    if (e->modifiers() & Qt::ControlModifier) {
        if (e->angleDelta().y() > 0)
            zoomIn(1);
        else
            zoomOut(1);
        updateLineNumberAreaWidth();
        return;
    }
    QPlainTextEdit::wheelEvent(e);
}

void CodeEditor::focusInEvent(QFocusEvent* e)
{
    m_completer->setWidget(this);
    m_checkTimer->start(0);   // another script this one requires may have changed
    QPlainTextEdit::focusInEvent(e);
}

void CodeEditor::focusOutEvent(QFocusEvent* e)
{
    m_callTip->hide();
    QPlainTextEdit::focusOutEvent(e);
}

// ----------------------------------------------------------- indentation

void CodeEditor::insertNewlineWithIndent()
{
    QTextCursor c = textCursor();
    const QString lineBeforeCursor = c.block().text().left(c.positionInBlock());
    QString indent = leadingWhitespace(lineBeforeCursor);
    if (opensBlock(lineBeforeCursor))
        indent += EditorSettings::instance().indentUnit();
    c.insertText("\n" + indent);
    setTextCursor(c);
}

void CodeEditor::indentSelection(bool unindent)
{
    const EditorSettings& s = EditorSettings::instance();
    QTextCursor c = textCursor();
    QTextBlock first = document()->findBlock(c.selectionStart());
    QTextBlock last = document()->findBlock(c.selectionEnd());
    if (c.hasSelection() && c.selectionEnd() == last.position() && last != first)
        last = last.previous();   // selection ends at column 0: skip that line

    c.beginEditBlock();
    for (QTextBlock b = first; b.isValid(); b = b.next()) {
        QTextCursor lc(b);
        if (unindent) {
            const QString ws = leadingWhitespace(b.text());
            const int remove = ws.startsWith('\t') ? 1 : qMin<int>(int(ws.size()), s.indentWidth);
            lc.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor, remove);
            lc.removeSelectedText();
        } else {
            lc.insertText(s.indentUnit());
        }
        if (b == last)
            break;
    }
    c.endEditBlock();
}

void CodeEditor::toggleComment()
{
    QTextCursor c = textCursor();
    QTextBlock first = document()->findBlock(c.selectionStart());
    QTextBlock last = document()->findBlock(c.selectionEnd());
    if (c.hasSelection() && c.selectionEnd() == last.position() && last != first)
        last = last.previous();

    // Comment out unless every non-empty line is already a comment.
    bool allCommented = true;
    int minIndent = INT_MAX;
    for (QTextBlock b = first; b.isValid(); b = b.next()) {
        const QString t = b.text();
        if (!t.trimmed().isEmpty()) {
            allCommented &= t.trimmed().startsWith("--");
            minIndent = qMin(minIndent, int(leadingWhitespace(t).size()));
        }
        if (b == last)
            break;
    }
    if (minIndent == INT_MAX)
        return;

    c.beginEditBlock();
    for (QTextBlock b = first; b.isValid(); b = b.next()) {
        const QString t = b.text();
        if (!t.trimmed().isEmpty()) {
            QTextCursor lc(b);
            if (allCommented) {
                const int at = int(t.indexOf("--"));
                const int len = t.mid(at, 3) == "-- " ? 3 : 2;
                lc.setPosition(b.position() + at);
                lc.setPosition(b.position() + at + len, QTextCursor::KeepAnchor);
                lc.removeSelectedText();
            } else {
                lc.setPosition(b.position() + minIndent);
                lc.insertText("-- ");
            }
        }
        if (b == last)
            break;
    }
    c.endEditBlock();
}

void CodeEditor::goToLine(int line)
{
    const QTextBlock block = document()->findBlockByNumber(qBound(1, line, blockCount()) - 1);
    setTextCursor(QTextCursor(block));
    centerCursor();
    setFocus();
}

void CodeEditor::markErrorLine(int line)
{
    m_errorBlock = (line >= 1 && line <= blockCount()) ? line - 1 : -1;
    highlightCurrentLine();
}

// ------------------------------------------------------- code intelligence

CodeEditor::~CodeEditor()
{
    if (!m_filePath.isEmpty())
        TypeChecker::instance().clearOverride(m_filePath);   // other scripts see the saved file again
}

void CodeEditor::setFilePath(const QString& path)
{
    if (path == m_filePath)
        return;
    if (!m_filePath.isEmpty())
        TypeChecker::instance().clearOverride(m_filePath);
    m_filePath = path;
    m_checkTimer->start(0);
}

const ScriptAnalyzer& CodeEditor::analyzer()
{
    if (!m_analyzer || m_analyzerRevision != document()->revision()) {
        m_analyzer = std::make_unique<ScriptAnalyzer>(toPlainText(), m_filePath);
        m_analyzerRevision = document()->revision();
    }
    return *m_analyzer;
}

QString CodeEditor::wordBeforeCursor() const
{
    const QTextCursor c = textCursor();
    const QString line = c.block().text().left(c.positionInBlock());
    int i = int(line.size());
    while (i > 0 && isIdentChar(line[i - 1]))
        --i;
    return line.mid(i);
}

void CodeEditor::showCompletions()
{
    updateCompletions(true);
}

void CodeEditor::updateCompletions(bool forced)
{
    QAbstractItemView* popup = m_completer->popup();
    const QTextCursor cursor = textCursor();
    const QString lineBefore = cursor.block().text().left(cursor.positionInBlock());
    if (inCommentOrString(lineBefore)) {
        popup->hide();
        return;
    }

    const QString prefix = wordBeforeCursor();
    const QString beforeWord = toPlainText().left(cursor.position() - int(prefix.size()));
    QString trimmed = beforeWord;
    while (!trimmed.isEmpty() && (trimmed.back() == ' ' || trimmed.back() == '\t'))
        trimmed.chop(1);
    const QChar op = trimmed.isEmpty() ? QChar() : trimmed.back();
    // "a.b" member access - but not ".." (concatenation) or a number like "3."
    const bool afterDot = (op == '.' || op == ':') && !trimmed.endsWith("..");

    const ScriptAnalyzer& a = analyzer();
    QList<ApiEntry> entries;
    m_completingTableKey = false;

    if (afterDot) {
        const QString owner = ScriptAnalyzer::expressionBefore(trimmed.left(trimmed.size() - 1));
        if (owner.isEmpty()) {
            popup->hide();
            return;
        }
        entries = a.memberCompletions(owner, op == ':');
    } else {
        const ScriptAnalyzer::Call call = a.callAt(beforeWord);
        if (call.valid && call.atTableKey) {
            // world.spawn({ na| -> the fields of EntityProps
            entries = a.membersOf(call.tableType);
            m_completingTableKey = true;
        } else {
            if (!forced && prefix.size() < 2) {
                popup->hide();
                return;
            }
            entries = a.globalCompletions();
        }
    }

    std::sort(entries.begin(), entries.end(), [](const ApiEntry& x, const ApiEntry& y) {
        return x.name.compare(y.name, Qt::CaseInsensitive) < 0;
    });

    m_completionModel->clear();
    for (const ApiEntry& e : entries) {
        // The word being typed shows up as a "word"; don't suggest it back.
        if (e.kind == ApiEntry::Variable && e.type.isEmpty() && e.name == prefix)
            continue;
        auto* item = new QStandardItem(e.name);
        item->setData(int(e.kind), KindRole);
        item->setData(e.detail(), DetailRole);
        item->setData(e.signature(), SignatureRole);
        item->setData(e.doc, DocRole);
        item->setEditable(false);
        m_completionModel->appendRow(item);
    }

    m_completer->setCompletionPrefix(prefix);
    const int count = m_completer->completionCount();
    if (count == 0 || (!forced && count == 1 && m_completer->currentCompletion() == prefix)) {
        popup->hide();
        return;
    }
    popup->setCurrentIndex(m_completer->completionModel()->index(0, 0));

    QRect rect = cursorRect();
    rect.translate(viewportMargins().left(), 0);
    rect.setWidth(qBound(260, popup->sizeHintForColumn(0) + 180, 460));
    m_completer->complete(rect);
    showDocFor(popup->currentIndex());
}

void CodeEditor::showDocFor(const QModelIndex& index)
{
    QAbstractItemView* popup = m_completer->popup();
    if (!index.isValid() || !popup->isVisible()) {
        m_docPopup->hide();
        return;
    }
    const QString signature = index.data(SignatureRole).toString();
    const QString doc = index.data(DocRole).toString();
    const int kind = index.data(KindRole).toInt();
    if (doc.isEmpty() && (kind == ApiEntry::Keyword || kind == ApiEntry::Variable)) {
        m_docPopup->hide();   // nothing useful to say
        return;
    }
    QString html = "<span style='font-family:Consolas'>" + signature.toHtmlEscaped() + "</span>";
    if (!doc.isEmpty())
        html += "<br>" + doc.toHtmlEscaped().replace('\n', "<br>");
    m_docPopup->setText(html);
    // Wide enough for the signature on one line (word wrap alone picks a narrow width).
    QFont mono("Consolas");
    mono.setPointSizeF(m_docPopup->font().pointSizeF());
    const int sigWidth = QFontMetrics(mono).horizontalAdvance(signature) + 24;
    m_docPopup->setFixedWidth(qBound(220, sigWidth, 420));
    m_docPopup->adjustSize();

    // Right of the list, or left if there's no room.
    const QRect list = popup->geometry();
    QPoint pos(list.right() + 2, list.top());
    const QRect screen = popup->screen() ? popup->screen()->availableGeometry() : QRect();
    if (screen.isValid() && pos.x() + m_docPopup->width() > screen.right())
        pos.setX(list.left() - m_docPopup->width() - 2);
    m_docPopup->move(pos);
    m_docPopup->show();
}

void CodeEditor::updateCallTip()
{
    const QTextCursor cursor = textCursor();
    const QString lineBefore = cursor.block().text().left(cursor.positionInBlock());
    if (cursor.hasSelection() || inCommentOrString(lineBefore)) {
        m_callTip->hide();
        return;
    }
    const ScriptAnalyzer::Call call = analyzer().callAt(toPlainText().left(cursor.position()));
    if (!call.valid) {
        m_callTip->hide();
        return;
    }
    m_callTip->setText(htmlFor(call.function, call.argIndex));
    m_callTip->adjustSize();
    QRect r = cursorRect();
    r.translate(viewportMargins().left(), 0);
    QPoint pos = mapToGlobal(QPoint(r.left(), r.top() - m_callTip->height() - 4));
    if (pos.y() < 0)
        pos = mapToGlobal(QPoint(r.left(), r.bottom() + 4));
    m_callTip->move(pos);
    m_callTip->show();
}

bool CodeEditor::viewportEvent(QEvent* e)
{
    if (e->type() == QEvent::ToolTip) {
        auto* help = static_cast<QHelpEvent*>(e);
        QTextCursor c = cursorForPosition(help->pos());
        const QString text = c.block().text();
        int start = c.positionInBlock(), end = start;
        while (start > 0 && isIdentChar(text[start - 1])) --start;
        while (end < text.size() && isIdentChar(text[end])) ++end;
        const QRect wordRect = cursorRect(c);
        if (start == end || inCommentOrString(text.left(start))
            || qAbs(help->pos().y() - wordRect.center().y()) > wordRect.height()) {
            const QString diag = qAbs(help->pos().y() - wordRect.center().y()) > wordRect.height()
                               ? QString() : diagnosticsAt(c);
            if (!diag.isEmpty()) {
                QToolTip::showText(help->globalPos(), diag, viewport());
                return true;
            }
            QToolTip::hideText();
            return true;
        }
        const QString name = text.mid(start, end - start);
        const QString before = toPlainText().left(c.block().position() + start);
        QString owner;
        if (!before.isEmpty() && (before.back() == '.' || before.back() == ':') && !before.endsWith(".."))
            owner = ScriptAnalyzer::expressionBefore(before.left(before.size() - 1));
        ApiEntry entry;
        QString html = diagnosticsAt(c);
        if (analyzer().describe(owner, name, &entry))
            html += (html.isEmpty() ? "" : "<hr>") + htmlFor(entry);
        if (!html.isEmpty())
            QToolTip::showText(help->globalPos(), html, viewport());
        else
            QToolTip::hideText();
        return true;
    }
    return QPlainTextEdit::viewportEvent(e);
}

bool CodeEditor::eventFilter(QObject* obj, QEvent* e)
{
    if (obj == m_completer->popup() && e->type() == QEvent::Hide)
        m_docPopup->hide();
    return QPlainTextEdit::eventFilter(obj, e);
}

void CodeEditor::insertCompletion(const QString& completion)
{
    QTextCursor c = textCursor();
    c.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, int(wordBeforeCursor().size()));
    c.insertText(m_completingTableKey ? completion + " = " : completion);
    setTextCursor(c);
}

// ------------------------------------------------------------ type checking

void CodeEditor::runTypeCheck()
{
    const QString path = m_filePath.isEmpty() ? QStringLiteral("untitled.luau") : m_filePath;
    m_diagnostics = TypeChecker::instance().check(path, toPlainText());

    m_diagnosticRanges.clear();
    QTextDocument* doc = document();
    for (Diagnostic& d : m_diagnostics) {
        const QTextBlock b1 = doc->findBlockByNumber(d.line);
        const QTextBlock b2 = doc->findBlockByNumber(d.endLine);
        QTextCursor cur(doc);
        if (b1.isValid()) {
            const int p1 = b1.position() + qMin(d.column, b1.length() - 1);
            int p2 = b2.isValid() ? b2.position() + qMin(d.endColumn, b2.length() - 1) : p1;
            if (p2 <= p1) {
                // Zero-width (e.g. "expected 'end'"): underline the character
                // before, or the next one at the start of a line.
                p2 = p1 + 1;
                if (p2 > b1.position() + b1.length() - 1 && p1 > b1.position()) { p2 = p1; cur.setPosition(p1 - 1); }
                else cur.setPosition(p1);
            } else {
                cur.setPosition(p1);
            }
            cur.setPosition(qMin(p2, doc->characterCount() - 1), QTextCursor::KeepAnchor);
        }
        m_diagnosticRanges << cur;
    }
    highlightCurrentLine();
}

QString CodeEditor::diagnosticsAt(const QTextCursor& c) const
{
    const int pos = c.position();
    QStringList parts;
    for (int i = 0; i < m_diagnosticRanges.size() && i < m_diagnostics.size(); ++i) {
        const QTextCursor& r = m_diagnosticRanges[i];
        if (!r.hasSelection() || pos < r.selectionStart() || pos > r.selectionEnd())
            continue;
        const Diagnostic& d = m_diagnostics[i];
        const QColor col = d.severity == Diagnostic::Error ? theme::colors().logError : theme::colors().logWarning;
        QString head = d.severity == Diagnostic::Error ? "Error" : "Warning";
        if (!d.code.isEmpty())
            head += " (" + d.code + ")";
        parts << QString("<span style='color:%1'><b>%2</b></span><br><span style='white-space:pre-wrap'>%3</span>")
                     .arg(col.name(), head.toHtmlEscaped(), d.message.toHtmlEscaped());
    }
    return parts.join("<br>");
}

// ------------------------------------------------------- multiple cursors

namespace {

bool sameCursor(const QTextCursor& a, const QTextCursor& b)
{
    return a.position() == b.position() && a.anchor() == b.anchor();
}

} // namespace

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

void CodeEditor::paintEvent(QPaintEvent* e)
{
    QPlainTextEdit::paintEvent(e);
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
} // namespace lumen
