#pragma once
// FindBar: the inline Find / Replace bar shown under a script (Ctrl+F / Ctrl+H).

#include <QWidget>

class QCheckBox;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QWidget;

namespace lumen {

class FindBar : public QWidget
{
    Q_OBJECT
public:
    explicit FindBar(QPlainTextEdit* editor, QWidget* parent = nullptr);

    void showFind();
    void showReplace();

public slots:
    void findNext();
    void findPrevious();
    void replaceOne();
    void replaceAll();

protected:
    void keyPressEvent(QKeyEvent* e) override;

private:
    bool find(bool backwards);
    void setReplaceVisible(bool visible);

    QPlainTextEdit* m_editor;
    QLineEdit* m_find;
    QLineEdit* m_replace;
    QCheckBox* m_matchCase;
    QWidget* m_replaceRow;
};

} // namespace lumen
