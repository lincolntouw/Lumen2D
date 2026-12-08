#pragma once
// LandingPage: the start screen - New / Open buttons plus Recent Projects.
// It only emits signals; MainWindow does the actual opening.

#include <QWidget>

class QListWidget;
class QLabel;

namespace lumen {

class LandingPage : public QWidget
{
    Q_OBJECT
public:
    explicit LandingPage(QWidget* parent = nullptr);

    void refreshRecent();

signals:
    void newProjectRequested();
    void openProjectRequested();
    void openFolderRequested();
    void projectChosen(const QString& projectDir);

private:
    QListWidget* m_recent;
    QLabel* m_emptyHint;
};

} // namespace lumen
