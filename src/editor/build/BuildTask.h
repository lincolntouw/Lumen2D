#pragma once
// BuildTask: runs GameBuilder::build on a worker thread so the editor stays
// responsive while a game exports. Progress and the result come back as
// signals on the UI thread. One task per build; it deletes itself after
// finished() unless you keep it (MainWindow doesn't).
//
// BuildProgressBar: the status bar's view of a running build - stage text, an
// animated bar, files done / total, and a Cancel button. It flashes green or
// red when the build ends, then fades out.

#include "build/GameBuilder.h"
#include "core/Project.h"

#include <QWidget>

#include <atomic>

class QLabel;
class QThread;
class QToolButton;
class QVariantAnimation;

namespace lumen {

class BuildTask : public QObject
{
    Q_OBJECT
public:
    BuildTask(const Project& project, const BuildOptions& options, QObject* parent = nullptr);
    ~BuildTask() override;

    void start();
    void cancel() { m_cancel = true; }
    bool isRunning() const;
    void wait();                    // blocks until the worker is done (window closing)
    const BuildOptions& options() const { return m_options; }

signals:
    void progress(const QString& stage, int done, int total);
    void finished(const lumen::BuildResult& result);

private:
    Project m_project;
    BuildOptions m_options;
    QThread* m_thread = nullptr;
    std::atomic<bool> m_cancel{false};
};

class BuildProgressBar : public QWidget
{
    Q_OBJECT
public:
    explicit BuildProgressBar(QWidget* parent = nullptr);

    void begin(const QString& title);                       // "Building Feature Demo (demo)"
    void setProgress(const QString& stage, int done, int total);
    void finish(bool ok, const QString& message);           // flash, then hide after a few seconds

    QSize sizeHint() const override { return {420, 22}; }

signals:
    void cancelRequested();

protected:
    void paintEvent(QPaintEvent*) override;

private:
    enum class State { Running, Succeeded, Failed };
    State m_state = State::Running;
    QString m_title, m_stage;
    int m_done = 0, m_total = 0;
    double m_shown = 0;          // drawn fraction, eases towards m_done / m_total
    double m_phase = 0;          // stripe animation, 0..1
    double m_flash = 0;          // 1 right after finishing, fades to 0
    QToolButton* m_cancel;
    QVariantAnimation* m_tick;   // drives the stripes and easing
    QVariantAnimation* m_fade;
};

} // namespace lumen
