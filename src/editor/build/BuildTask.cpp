#include "build/BuildTask.h"

#include "core/Icons.h"
#include "core/Theme.h"

#include <QHBoxLayout>
#include <QPainter>
#include <QPainterPath>
#include <QThread>
#include <QTimer>
#include <QToolButton>
#include <QVariantAnimation>

#include <algorithm>
#include <cmath>

namespace lumen {

// ------------------------------------------------------------ BuildTask

BuildTask::BuildTask(const Project& project, const BuildOptions& options, QObject* parent)
    : QObject(parent)
    , m_project(project)
    , m_options(options)
{
    qRegisterMetaType<lumen::BuildResult>("lumen::BuildResult");
}

BuildTask::~BuildTask()
{
    if (m_thread) {
        m_cancel = true;
        m_thread->wait();
    }
}

void BuildTask::start()
{
    if (m_thread)
        return;
    m_thread = QThread::create([this] {
        BuildCallbacks cb;
        // Emitted from the worker; Qt queues them to receivers on the UI thread.
        cb.progress = [this](const QString& stage, int done, int total) { emit progress(stage, done, total); };
        cb.cancelled = [this] { return m_cancel.load(); };
        const BuildResult result = GameBuilder::build(m_project, m_options, cb);
        emit finished(result);
    });
    m_thread->setObjectName("GameBuilder");
    connect(m_thread, &QThread::finished, m_thread, &QObject::deleteLater);
    connect(m_thread, &QThread::finished, this, [this] { m_thread = nullptr; });
    m_thread->start(QThread::LowPriority);
}

bool BuildTask::isRunning() const
{
    return m_thread && m_thread->isRunning();
}

void BuildTask::wait()
{
    if (m_thread)
        m_thread->wait();
}

// ------------------------------------------------------- BuildProgressBar

namespace {
constexpr int BarHeight = 6;
}

BuildProgressBar::BuildProgressBar(QWidget* parent)
    : QWidget(parent)
    , m_cancel(new QToolButton(this))
    , m_tick(new QVariantAnimation(this))
    , m_fade(new QVariantAnimation(this))
{
    setMinimumWidth(300);
    m_cancel->setIcon(icons::get("x"));
    m_cancel->setAutoRaise(true);
    m_cancel->setToolTip("Cancel the build");
    m_cancel->setCursor(Qt::ArrowCursor);
    connect(m_cancel, &QToolButton::clicked, this, &BuildProgressBar::cancelRequested);

    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->addStretch();
    row->addWidget(m_cancel);

    // One endless animation drives everything that moves while building.
    m_tick->setStartValue(0.0);
    m_tick->setEndValue(1.0);
    m_tick->setDuration(900);
    m_tick->setLoopCount(-1);
    connect(m_tick, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        m_phase = v.toDouble();
        const double target = m_total > 0 ? double(m_done) / m_total : 0;
        m_shown += (target - m_shown) * 0.18;   // ease towards the real value
        if (std::abs(target - m_shown) < 0.001)
            m_shown = target;
        update();
    });

    m_fade->setStartValue(1.0);
    m_fade->setEndValue(0.0);
    m_fade->setDuration(4000);
    m_fade->setEasingCurve(QEasingCurve::InQuad);
    connect(m_fade, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        m_flash = v.toDouble();
        update();
    });
    connect(m_fade, &QVariantAnimation::finished, this, &QWidget::hide);
    hide();
}

void BuildProgressBar::begin(const QString& title)
{
    m_fade->stop();
    m_state = State::Running;
    m_title = title;
    m_stage = "Starting";
    m_done = m_total = 0;
    m_shown = 0;
    m_flash = 0;
    m_cancel->show();
    m_cancel->setEnabled(true);
    m_tick->start();
    show();
    update();
}

void BuildProgressBar::setProgress(const QString& stage, int done, int total)
{
    m_stage = stage;
    m_done = done;
    m_total = total;
}

void BuildProgressBar::finish(bool ok, const QString& message)
{
    m_state = ok ? State::Succeeded : State::Failed;
    m_stage = message;
    if (ok)
        m_shown = 1;
    m_tick->stop();
    m_cancel->hide();
    m_fade->start();
    update();
}

void BuildProgressBar::paintEvent(QPaintEvent*)
{
    const theme::Colors& c = theme::colors();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    const QColor green(76, 175, 80), red(229, 83, 75);
    QColor fill = m_state == State::Succeeded ? green : m_state == State::Failed ? red : c.accent;
    const double fade = m_state == State::Running ? 1.0 : std::max(0.0, m_flash);

    // Text: "Building X · Copying game files · 120 / 340 files · 35%"
    const int right = m_cancel->isVisible() ? m_cancel->x() - 6 : width();
    QString text = m_title.isEmpty() ? m_stage : m_title + "  ·  " + m_stage;
    if (m_state == State::Running && m_total > 0)
        text += QStringLiteral("  ·  %1 / %2 files  ·  %3%").arg(m_done).arg(m_total).arg(qRound(100.0 * m_done / m_total));
    QColor textColor = m_state == State::Running ? c.text : fill.lighter(130);
    textColor.setAlphaF(std::min(1.0, 0.25 + fade));
    p.setPen(textColor);
    const QRect textRect(0, 0, right, height() - BarHeight - 2);
    p.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter,
               fontMetrics().elidedText(text, Qt::ElideMiddle, textRect.width()));

    // Track and bar.
    const QRectF track(0.5, height() - BarHeight - 1.5, right - 1.0, BarHeight);
    QColor trackColor = c.border;
    trackColor.setAlphaF(trackColor.alphaF() * fade);
    p.setPen(Qt::NoPen);
    p.setBrush(trackColor);
    p.drawRoundedRect(track, BarHeight / 2.0, BarHeight / 2.0);

    // A failed / cancelled build stays red where it stopped (all red if it never got going).
    double fraction = std::clamp(m_shown, 0.0, 1.0);
    if (m_state == State::Failed && fraction <= 0)
        fraction = 1.0;
    if (fraction <= 0 && m_state == State::Running) {
        // Nothing counted yet: a short block sweeping back and forth.
        const double w = track.width() * 0.18;
        const double x = track.left() + (track.width() - w) * (0.5 - 0.5 * std::cos(m_phase * 6.283185307179586));
        p.setBrush(fill);
        p.drawRoundedRect(QRectF(x, track.top(), w, track.height()), BarHeight / 2.0, BarHeight / 2.0);
        return;
    }
    const QRectF bar(track.left(), track.top(), std::max(track.height(), track.width() * fraction), track.height());
    QPainterPath clip;
    clip.addRoundedRect(bar, BarHeight / 2.0, BarHeight / 2.0);
    p.setClipPath(clip);

    QLinearGradient grad(bar.topLeft(), bar.topRight());
    grad.setColorAt(0, fill.darker(115));
    grad.setColorAt(1, fill.lighter(125));
    if (m_state != State::Running) {   // flash: brightest right when it ends
        QColor flash = fill.lighter(100 + int(60 * fade));
        flash.setAlphaF(std::max(0.15, fade));
        grad.setColorAt(0, flash);
        grad.setColorAt(1, flash);
    }
    p.fillRect(bar, grad);

    if (m_state == State::Running) {
        // Moving diagonal stripes, so it's clearly alive even between file counts.
        QColor stripe(255, 255, 255, 46);
        p.setBrush(stripe);
        const double spacing = 14, offset = m_phase * spacing;
        for (double x = bar.left() - spacing * 2 + offset; x < bar.right() + spacing; x += spacing) {
            QPolygonF s;
            s << QPointF(x, bar.bottom()) << QPointF(x + 6, bar.bottom())
              << QPointF(x + 6 + bar.height(), bar.top()) << QPointF(x + bar.height(), bar.top());
            p.drawPolygon(s);
        }
        // A soft glow at the leading edge.
        QRadialGradient glow(QPointF(bar.right() - 2, bar.center().y()), 18);
        glow.setColorAt(0, QColor(255, 255, 255, 110));
        glow.setColorAt(1, QColor(255, 255, 255, 0));
        p.fillRect(bar, glow);
    }
}

} // namespace lumen
