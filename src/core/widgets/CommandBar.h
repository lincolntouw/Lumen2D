#pragma once
// CommandBar: a one-line Luau prompt for the running game, like Roblox
// Studio's command bar. Type `world.find("Player").x = 100` and press Enter.
// An expression shows its value below the line; errors show in red. Up/Down
// go through earlier commands (remembered across runs). Everything is also
// written to the Output.
//
// Used by Studio (View > Command Bar) and by demo builds (Ctrl+4).

#include <QStringList>
#include <QWidget>

class QLabel;
class QLineEdit;

namespace lumen {

class GameSession;

class CommandBar : public QWidget
{
    Q_OBJECT
public:
    explicit CommandBar(GameSession* session, QWidget* parent = nullptr);

    void focusInput();   // shows the cursor in the line, ready to type

protected:
    bool eventFilter(QObject* obj, QEvent* e) override;   // Up/Down history, Esc

private:
    void run();
    void showResult(const QString& text, const QColor& color);
    void updatePlaceholder();

    GameSession* m_session;
    QLineEdit* m_input;
    QLabel* m_result;
    QStringList m_history;   // oldest first
    int m_historyPos = -1;   // -1 = not browsing
    QString m_draft;         // what was typed before browsing history
};

} // namespace lumen
