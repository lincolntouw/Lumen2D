#include "core/widgets/CommandBar.h"

#include "core/GameSession.h"
#include "core/Theme.h"

#include <QFontDatabase>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QSettings>
#include <QVBoxLayout>

#include <algorithm>

namespace lumen {

namespace {
constexpr const char* HistoryKey = "commandBar/history";
constexpr int MaxHistory = 100;
}

CommandBar::CommandBar(GameSession* session, QWidget* parent)
    : QWidget(parent)
    , m_session(session)
    , m_input(new QLineEdit)
    , m_result(new QLabel)
{
    setWindowTitle("Command Bar");
    m_history = QSettings().value(HistoryKey).toStringList();

    const QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    m_input->setFont(mono);
    m_input->setClearButtonEnabled(true);
    m_input->installEventFilter(this);
    m_input->setToolTip("Runs one line of Luau in the running game.\n"
                        "Enter: run   Up/Down: earlier commands   Esc: clear\n"
                        "An expression shows its value, e.g. world.find(\"Player\").x");
    m_result->setFont(mono);
    m_result->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_result->setMinimumWidth(1);   // long results don't widen the window

    auto* prompt = new QLabel(">");
    prompt->setFont(mono);
    prompt->setObjectName("DimLabel");

    auto* line = new QHBoxLayout;
    line->setContentsMargins(0, 0, 0, 0);
    line->addWidget(prompt);
    line->addWidget(m_input, 1);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 4, 6, 4);
    layout->setSpacing(2);
    layout->addLayout(line);
    layout->addWidget(m_result);

    connect(m_input, &QLineEdit::returnPressed, this, &CommandBar::run);
    connect(session, &GameSession::started, this, &CommandBar::updatePlaceholder);
    connect(session, &GameSession::stopped, this, &CommandBar::updatePlaceholder);
    updatePlaceholder();
    showResult({}, {});
}

void CommandBar::focusInput()
{
    m_input->setFocus();
    m_input->selectAll();
}

void CommandBar::updatePlaceholder()
{
    m_input->setPlaceholderText(m_session->isRunning()
        ? QStringLiteral("Luau, e.g.  world.find(\"Player\").x = 100   or   #world.all()")
        : QStringLiteral("Press Play, then run Luau in the game here"));
}

void CommandBar::showResult(const QString& text, const QColor& color)
{
    const QString shown = text.isEmpty() ? QStringLiteral(" ") : text.simplified();   // keep the row's height
    m_result->setText(m_result->fontMetrics().elidedText(shown, Qt::ElideRight, std::max(50, m_result->width())));
    m_result->setToolTip(text);
    m_result->setStyleSheet(color.isValid() ? QStringLiteral("color: %1").arg(color.name()) : QString());
}

void CommandBar::run()
{
    const QString code = m_input->text().trimmed();
    if (code.isEmpty())
        return;
    if (m_history.isEmpty() || m_history.last() != code) {
        m_history << code;
        while (m_history.size() > MaxHistory)
            m_history.removeFirst();
        QSettings().setValue(HistoryKey, m_history);
    }
    m_historyPos = -1;

    const GameSession::CommandResult r = m_session->runCommand(code);
    const theme::Colors& c = theme::colors();
    if (!r.ok) {
        showResult(r.text, c.logError);
        return;   // keep the line, to fix it
    }
    if (r.waiting)
        showResult("(waiting: the rest runs in the background)", c.dimText);
    else if (r.text.isEmpty())
        showResult("ok", c.dimText);
    else
        showResult("= " + r.text, QColor());
    m_input->clear();
}

bool CommandBar::eventFilter(QObject* obj, QEvent* e)
{
    if (obj == m_input && e->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent*>(e)->key();
        if ((key == Qt::Key_Up || key == Qt::Key_Down) && !m_history.isEmpty()) {
            if (m_historyPos < 0) {
                if (key == Qt::Key_Down)
                    return true;
                m_draft = m_input->text();
                m_historyPos = int(m_history.size());
            }
            m_historyPos += key == Qt::Key_Up ? -1 : 1;
            if (m_historyPos < 0)
                m_historyPos = 0;
            if (m_historyPos >= m_history.size()) {   // past the newest: back to the draft
                m_historyPos = -1;
                m_input->setText(m_draft);
            } else {
                m_input->setText(m_history[m_historyPos]);
            }
            return true;
        }
        if (key == Qt::Key_Escape && !m_input->text().isEmpty()) {
            m_input->clear();
            m_historyPos = -1;
            return true;
        }
    }
    return QWidget::eventFilter(obj, e);
}

} // namespace lumen
