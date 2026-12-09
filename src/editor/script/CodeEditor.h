#pragma once
// CodeEditor: a plain-text code editor with line numbers, current-line
// highlight, auto-indent, Tab/Shift+Tab indenting, comment toggling and
// code intelligence:
//   - autocomplete popup with kind icons, signatures and a doc panel
//   - hover tooltips (signature + docs) over API names and your variables
//   - call tips: the parameters of the function you're typing arguments for
//   - multiple cursors: Alt+Click adds/removes one, Ctrl+Alt+Up/Down adds one
//     on the line above/below, Ctrl+D selects the next match of the word or
//     selection, Ctrl+Shift+L selects every match, Esc goes back to one.
//     Typing, Backspace/Delete, Enter, Tab, arrows/Home/End (with Shift) and
//     copy/cut/paste work at every cursor
//   - box selection: Shift+Alt+drag or Shift+Alt+arrows (a cursor per line)
//   - Alt+Up/Down moves the current line(s); matching brackets are highlighted;
//     ( [ { " ' ` close themselves (EditorSettings::autoClose)
//   - type errors and lint warnings as squiggles (TypeChecker), shown in
//     the hover tooltip; checked ~0.5 s after you stop typing
// What it knows comes from ApiDatabase (resources/api/*.d.luau) and
// ScriptAnalyzer (types inferred from the script). Follows EditorSettings.
// Syntax colours are added separately by a QSyntaxHighlighter.

#include "TypeChecker.h"

#include <QPlainTextEdit>
#include <QTextCursor>

#include <memory>

class QCompleter;
class QLabel;
class QStandardItemModel;
class QTimer;

namespace lumen {

class ScriptAnalyzer;
struct ApiEntry;

class CodeEditor : public QPlainTextEdit
{
    Q_OBJECT
public:
    explicit CodeEditor(QWidget* parent = nullptr);
    ~CodeEditor() override;

    // The file being edited; lets require("...") completion find modules.
    // Code intelligence (completion, hovers, call tips, type checking, Luau
    // comments and block indent) is only on for .luau / .lua files (and
    // untitled ones); other text files are edited as plain text.
    void setFilePath(const QString& path);
    bool isLuau() const { return m_luau; }
    static bool isLuauPath(const QString& path);
    const QVector<Diagnostic>& diagnostics() const { return m_diagnostics; }

    int lineNumberAreaWidth() const;
    void paintLineNumbers(QPaintEvent* event);
    int cursorCount() const { return 1 + int(m_extraCursors.size()); }

public slots:
    void toggleComment();
    void goToLine(int line);   // 1-based
    void markErrorLine(int line);   // red line until the text is edited; 0 clears
    void showCompletions();    // Ctrl+Space
    void applySettings();      // re-read EditorSettings + theme colours
    void runTypeCheck();       // normally called by a timer after edits

protected:
    void resizeEvent(QResizeEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void paintEvent(QPaintEvent* e) override;
    bool event(QEvent* e) override;                  // claims the multi-cursor shortcuts
    void wheelEvent(QWheelEvent* e) override;
    void focusInEvent(QFocusEvent* e) override;
    void focusOutEvent(QFocusEvent* e) override;
    bool viewportEvent(QEvent* e) override;          // hover tooltips
    bool eventFilter(QObject* obj, QEvent* e) override;

private:
    void updateLineNumberAreaWidth();
    void updateLineNumberArea(const QRect& rect, int dy);
    void highlightCurrentLine();
    void indentSelection(bool unindent);
    void insertNewlineWithIndent();
    void moveLines(int direction);                   // Alt+Up/Down
    bool handleAutoClose(QKeyEvent* e);
    bool handleCursorKeys(QKeyEvent* e);   // multi-cursor / box / line-moving keys
    void afterTyping(QKeyEvent* e);        // call tip + suggestions after a key              // true = handled (pairs, typing over closers)
    QList<QTextEdit::ExtraSelection> bracketMatch() const;

    // box selection (Shift+Alt): one cursor per line between anchor and head
    int columnAtPoint(const QPoint& viewportPos) const;
    int visualColumn(const QTextCursor& c) const;
    void applyBoxSelection();
    bool m_boxSelecting = false;                     // mouse drag in progress
    bool m_boxActive = false;                        // keyboard can keep extending it
    int m_boxAnchorBlock = 0, m_boxAnchorCol = 0, m_boxHeadBlock = 0, m_boxHeadCol = 0;

    // multiple cursors (textCursor() is the main one)
    bool handleMultiCursorKey(QKeyEvent* e);         // false = not a multi-cursor key
    void addCursorVertically(int direction);         // -1 = line above, +1 = below
    void selectNextOccurrence(bool all);
    void setCursors(QList<QTextCursor> cursors);     // first = main; merges duplicates
    void clearExtraCursors();
    QList<QTextCursor> m_extraCursors;

    // code intelligence
    const ScriptAnalyzer& analyzer();     // cached until the text changes
    void updateCompletions(bool forced);
    // Settings > "Always list the allowed keys": after { , or Enter inside a
    // typed table, opens the key list with nothing typed yet.
    void maybeShowTableKeys();
    void insertCompletion(const QString& completion);
    void showDocFor(const QModelIndex& index);
    void updateCallTip();
    QString wordBeforeCursor() const;     // the identifier being typed
    QString diagnosticsAt(const QTextCursor& c) const;   // tooltip text, or empty

    QWidget* m_lineNumbers;
    QCompleter* m_completer;
    QStandardItemModel* m_completionModel;
    QString m_completionKey;   // what's in m_completionModel, to skip refilling it
    QLabel* m_docPopup;                   // docs beside the suggestion list
    QLabel* m_callTip;                    // parameters above the cursor
    bool m_completingTableKey = false;    // insert "name = " instead of "name"
    QString m_filePath;
    bool m_luau = true;
    std::unique_ptr<ScriptAnalyzer> m_analyzer;
    int m_analyzerRevision = -1;
    int m_errorBlock = -1;   // block marked by markErrorLine, or -1

    // type checking
    QTimer* m_checkTimer;
    QVector<Diagnostic> m_diagnostics;
    QList<QTextCursor> m_diagnosticRanges;   // one per diagnostic; moves with edits
};

} // namespace lumen
