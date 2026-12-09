#pragma once
// Small text helpers shared by the CodeEditor*.cpp files (not a public API).

#include <QRegularExpression>
#include <QString>

namespace lumen::codetext {

inline QString leadingWhitespace(const QString& s)
{
    int i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t'))
        ++i;
    return s.left(i);
}

// Lines after which the next line should be indented one level deeper.
inline bool opensBlock(QString line)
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
inline bool inCommentOrString(const QString& lineBeforeCursor)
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

inline bool isIdentChar(QChar c) { return c.isLetterOrNumber() || c == '_'; }

} // namespace lumen::codetext
