#pragma once
// OutputView: a read-only, colour-coded log (like Studio's Output window).
// Listens to the global LogBus automatically. Used by the editor's Output
// panel and the demo-build Output window (Ctrl+1).
//
// With setLinksEnabled(true), "scripts/foo.luau:12" in a message becomes a
// link; clicking it emits locationClicked(path, line).

#include "core/LogBus.h"

#include <QPlainTextEdit>

namespace lumen {

class OutputView : public QPlainTextEdit
{
    Q_OBJECT
public:
    explicit OutputView(QWidget* parent = nullptr);

    void setLinksEnabled(bool enabled) { m_links = enabled; }

public slots:
    void appendMessage(lumen::LogLevel level, const QString& text);

signals:
    // `path` is as written in the message (relative to the project), `line` is 1-based.
    void locationClicked(const QString& path, int line);

protected:
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    QString linkAt(const QPoint& pos) const;

    bool m_links = false;
};

} // namespace lumen
