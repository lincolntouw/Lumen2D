#include "LuauHighlighter.h"

#include "EditorSettings.h"

#include "core/Theme.h"

namespace lumen {

namespace {
QTextCharFormat fmt(const QColor& color, bool bold = false, bool italic = false)
{
    QTextCharFormat f;
    f.setForeground(color);
    if (bold)
        f.setFontWeight(QFont::Bold);
    f.setFontItalic(italic);
    return f;
}
} // namespace

void LuauHighlighter::applyTheme()
{
    // Colours are defined in core/Theme.cpp (dark + light).
    const theme::Colors& c = theme::colors();
    m_keyword = fmt(c.synKeyword, true);
    m_builtin = fmt(c.synBuiltin);
    m_number = fmt(c.synNumber);
    m_string = fmt(c.synString);
    m_comment = fmt(c.synComment, false, true);
    m_function = fmt(c.synFunction);
    m_self = fmt(c.synKeyword);
    rehighlight();
}

LuauHighlighter::LuauHighlighter(QTextDocument* doc)
    : QSyntaxHighlighter(doc)
    , m_keywordRe(R"(\b(and|break|const|continue|do|else|elseif|end|export|false|for|function|if|in|local|nil|not|or|repeat|return|then|true|type|until|while)\b)")
    // Luau standard library + the Lumen2D API (keep in sync with docs/SCRIPTING_API.md).
    , m_builtinRe(R"(\b(print|warn|require|error|assert|pcall|xpcall|select|type|typeof|tostring|tonumber|pairs|ipairs|next|unpack|rawget|rawset|rawequal|rawlen|setmetatable|getmetatable|math|string|table|coroutine|bit32|utf8|os|buffer|vector|debug|gcinfo|newproxy|world|input|game|camera|task|Color|Window|Joint|Enum|Random|Signal|Sound|fs)\b)")
    , m_numberRe(R"(\b(0[xX][0-9a-fA-F_]+|0[bB][01_]+|\d[\d_]*(\.[\d_]+)?([eE][+-]?\d+)?)\b)")
    , m_functionRe(R"(\bfunction\s+([A-Za-z_][\w.:]*))")
    , m_selfRe(R"(\bself\b)")
{
    applyTheme();
    connect(&EditorSettings::instance(), &EditorSettings::changed, this, &LuauHighlighter::applyTheme);
}

void LuauHighlighter::highlightBlock(const QString& text)
{
    setCurrentBlockState(Normal);
    const int n = int(text.length());
    int i = 0;

    // Continue a multi-line --[[ comment ]] or [[ string ]] from the line above.
    const int prev = previousBlockState();
    if (prev == InLongComment || prev == InLongString) {
        i = finishLong(text, 0, prev == InLongComment ? m_comment : m_string, BlockState(prev));
        if (i < 0)
            return;
    }

    int codeStart = i;
    while (i < n) {
        const QChar c = text[i];

        if (c == '-' && text.mid(i, 2) == "--") {
            highlightCode(text, codeStart, i);
            if (text.mid(i + 2, 2) == "[[") {
                setFormat(i, 4, m_comment);
                i = finishLong(text, i + 4, m_comment, InLongComment);
                if (i < 0)
                    return;
            } else {
                setFormat(i, n - i, m_comment);
                return;
            }
            codeStart = i;
            continue;
        }

        if (c == '[' && text.mid(i, 2) == "[[") {
            highlightCode(text, codeStart, i);
            setFormat(i, 2, m_string);
            i = finishLong(text, i + 2, m_string, InLongString);
            if (i < 0)
                return;
            codeStart = i;
            continue;
        }

        if (c == '"' || c == '\'' || c == '`') {
            highlightCode(text, codeStart, i);
            int j = i + 1;
            while (j < n && text[j] != c) {
                if (text[j] == '\\')
                    ++j;   // skip escaped char
                ++j;
            }
            const int end = qMin(j + 1, n);
            setFormat(i, end - i, m_string);
            i = end;
            codeStart = i;
            continue;
        }
        ++i;
    }
    highlightCode(text, codeStart, n);
}

int LuauHighlighter::finishLong(const QString& text, int from, const QTextCharFormat& format, BlockState state)
{
    const int close = int(text.indexOf("]]", from));
    if (close < 0) {
        setFormat(from, int(text.length()) - from, format);
        setCurrentBlockState(state);
        return -1;
    }
    setFormat(from, close + 2 - from, format);
    return close + 2;
}

void LuauHighlighter::highlightCode(const QString& text, int start, int end)
{
    if (end <= start)
        return;
    const QString code = text.mid(start, end - start);

    auto apply = [&](const QRegularExpression& re, const QTextCharFormat& f, int group = 0) {
        auto it = re.globalMatch(code);
        while (it.hasNext()) {
            const auto m = it.next();
            setFormat(start + int(m.capturedStart(group)), int(m.capturedLength(group)), f);
        }
    };
    apply(m_numberRe, m_number);
    apply(m_builtinRe, m_builtin);
    apply(m_selfRe, m_self);
    apply(m_keywordRe, m_keyword);
    apply(m_functionRe, m_function, 1);
}

} // namespace lumen
