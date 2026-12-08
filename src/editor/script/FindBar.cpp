#include "FindBar.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTextDocument>
#include <QToolButton>
#include <QVBoxLayout>

namespace lumen {

FindBar::FindBar(QPlainTextEdit* editor, QWidget* parent)
    : QWidget(parent)
    , m_editor(editor)
    , m_find(new QLineEdit)
    , m_replace(new QLineEdit)
    , m_matchCase(new QCheckBox("Match case"))
    , m_replaceRow(new QWidget)
{
    m_find->setPlaceholderText("Find");
    m_replace->setPlaceholderText("Replace with");

    auto button = [this](const QString& text, void (FindBar::*slot)()) {
        auto* b = new QPushButton(text);
        connect(b, &QPushButton::clicked, this, slot);
        return b;
    };
    auto* close = new QToolButton;
    close->setText(QStringLiteral("✕"));
    close->setAutoRaise(true);
    connect(close, &QToolButton::clicked, this, [this] { hide(); m_editor->setFocus(); });

    auto* findRow = new QHBoxLayout;
    findRow->addWidget(m_find, 1);
    findRow->addWidget(button("Previous", &FindBar::findPrevious));
    findRow->addWidget(button("Next", &FindBar::findNext));
    findRow->addWidget(m_matchCase);
    findRow->addWidget(close);

    auto* replaceRow = new QHBoxLayout(m_replaceRow);
    replaceRow->setContentsMargins(0, 0, 0, 0);
    replaceRow->addWidget(m_replace, 1);
    replaceRow->addWidget(button("Replace", &FindBar::replaceOne));
    replaceRow->addWidget(button("Replace All", &FindBar::replaceAll));

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 4, 6, 4);
    layout->setSpacing(4);
    layout->addLayout(findRow);
    layout->addWidget(m_replaceRow);
    setAttribute(Qt::WA_StyledBackground);   // colours: lumen--FindBar in core/Theme.cpp

    connect(m_find, &QLineEdit::returnPressed, this, &FindBar::findNext);
    connect(m_replace, &QLineEdit::returnPressed, this, &FindBar::replaceOne);
    hide();
}

void FindBar::showFind()
{
    setReplaceVisible(false);
}

void FindBar::showReplace()
{
    setReplaceVisible(true);
}

void FindBar::setReplaceVisible(bool visible)
{
    const QString selected = m_editor->textCursor().selectedText();
    if (!selected.isEmpty() && !selected.contains(QChar::ParagraphSeparator))
        m_find->setText(selected);
    m_replaceRow->setVisible(visible);
    show();
    m_find->setFocus();
    m_find->selectAll();
}

bool FindBar::find(bool backwards)
{
    const QString text = m_find->text();
    if (text.isEmpty())
        return false;
    QTextDocument::FindFlags flags;
    if (backwards)
        flags |= QTextDocument::FindBackward;
    if (m_matchCase->isChecked())
        flags |= QTextDocument::FindCaseSensitively;

    if (m_editor->find(text, flags))
        return true;

    // Wrap around.
    QTextCursor c = m_editor->textCursor();
    c.movePosition(backwards ? QTextCursor::End : QTextCursor::Start);
    m_editor->setTextCursor(c);
    return m_editor->find(text, flags);
}

void FindBar::findNext()     { find(false); }
void FindBar::findPrevious() { find(true); }

void FindBar::replaceOne()
{
    QTextCursor c = m_editor->textCursor();
    const Qt::CaseSensitivity cs = m_matchCase->isChecked() ? Qt::CaseSensitive : Qt::CaseInsensitive;
    if (c.hasSelection() && QString::compare(c.selectedText(), m_find->text(), cs) == 0)
        c.insertText(m_replace->text());
    find(false);
}

void FindBar::replaceAll()
{
    const QString text = m_find->text();
    if (text.isEmpty())
        return;
    QTextDocument::FindFlags flags;
    if (m_matchCase->isChecked())
        flags |= QTextDocument::FindCaseSensitively;

    QTextCursor edit(m_editor->document());
    edit.beginEditBlock();   // one undo step for everything
    QTextCursor c(m_editor->document());
    while (!(c = m_editor->document()->find(text, c, flags)).isNull())
        c.insertText(m_replace->text());
    edit.endEditBlock();
}

void FindBar::keyPressEvent(QKeyEvent* e)
{
    if (e->key() == Qt::Key_Escape) {
        hide();
        m_editor->setFocus();
        return;
    }
    QWidget::keyPressEvent(e);
}

} // namespace lumen
