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
    void setFilePath(const QString& path);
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
    void insertCompletion(const QString& completion);
    void showDocFor(const QModelIndex& index);
    void updateCallTip();
    QString wordBeforeCursor() const;     // the identifier being typed
    QString diagnosticsAt(const QTextCursor& c) const;   // tooltip text, or empty

    QWidget* m_lineNumbers;
    QCompleter* m_completer;
    QStandardItemModel* m_completionModel;
    QLabel* m_docPopup;                   // docs beside the suggestion list
    QLabel* m_callTip;                    // parameters above the cursor
    bool m_completingTableKey = false;    // insert "name = " instead of "name"
    QString m_filePath;
    std::unique_ptr<ScriptAnalyzer> m_analyzer;
    int m_analyzerRevision = -1;
    int m_errorBlock = -1;   // block marked by markErrorLine, or -1

    // type checking
    QTimer* m_checkTimer;
    QVector<Diagnostic> m_diagnostics;
    QList<QTextCursor> m_diagnosticRanges;   // one per diagnostic; moves with edits
};

} // namespace lumen
