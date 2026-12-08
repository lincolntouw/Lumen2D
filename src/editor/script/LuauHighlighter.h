#pragma once
// LuauHighlighter: syntax colouring for Luau, using a small hand-written
// scanner so that strings and comments are handled correctly (e.g. "--" inside
// a string is NOT a comment). Colours are in LuauHighlighter.cpp.

#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>

namespace lumen {

class LuauHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT
public:
    explicit LuauHighlighter(QTextDocument* doc);

    void applyTheme();   // re-reads theme::colors() and re-colours the document

protected:
    void highlightBlock(const QString& text) override;

private:
    enum BlockState { Normal = 0, InLongComment = 1, InLongString = 2 };

    void highlightCode(const QString& text, int start, int end);
    // Formats until the closing "]]"; returns the index after it, or -1 if the
    // long comment/string continues on the next line.
    int finishLong(const QString& text, int from, const QTextCharFormat& fmt, BlockState state);

    QTextCharFormat m_keyword, m_builtin, m_number, m_string, m_comment, m_function, m_self;
    QRegularExpression m_keywordRe, m_builtinRe, m_numberRe, m_functionRe, m_selfRe;
};

} // namespace lumen
