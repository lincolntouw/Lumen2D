#include "core/Particles.h"

#include <QPainter>
#include <QRandomGenerator>

#include <algorithm>
#include <cmath>

namespace lumen {

namespace {

double random(double lo, double hi) { return lo + QRandomGenerator::global()->generateDouble() * (hi - lo); }

QColor mix(const QColor& a, const QColor& b, double t)
{
    return QColor::fromRgbF(float(a.redF() + (b.redF() - a.redF()) * t), float(a.greenF() + (b.greenF() - a.greenF()) * t),
                            float(a.blueF() + (b.blueF() - a.blueF()) * t), float(a.alphaF() + (b.alphaF() - a.alphaF()) * t));
}

} // namespace

int ParticleSystem::burst(const BurstOptions& o)
{
    const int count = std::clamp(o.count, 0, MaxParticles);
    if (count == 0 || o.colors.isEmpty())
        return 0;
    // Make room: drop the oldest.
    const int overflow = int(m_particles.size()) + count - MaxParticles;
    if (overflow > 0)
        m_particles.erase(m_particles.begin(), m_particles.begin() + overflow);

    constexpr double Deg = 3.14159265358979323846 / 180;
    const double spread = std::clamp(o.spread, 0.0, 360.0);
    for (int i = 0; i < count; ++i) {
        Particle p;
        p.pos = o.at;
        const double a = (o.angle + random(-spread / 2, spread / 2)) * Deg;
        const double speed = o.speed * random(0.4, 1.0);
        p.vel = QPointF(std::cos(a), std::sin(a)) * speed;
        p.life = std::max(0.01, o.life * random(0.6, 1.0));
        p.size = std::max(0.0, o.size);
        p.endSize = std::max(0.0, o.endSize);
        p.gravity = o.gravity;
        p.drag = std::max(0.0, o.drag);
        p.color = o.colors[int(QRandomGenerator::global()->bounded(o.colors.size()))];
        p.endColor = o.endColor;
        p.square = o.square;
        p.fade = o.fade;
        p.screenSpace = o.screenSpace;
        if (p.square) {
            p.rotation = random(0, 360);
            p.spin = random(-540, 540);
        }
        m_particles.push_back(p);
    }
    return count;
}

void ParticleSystem::update(double dt, QPointF gravity)
{
    if (m_particles.empty() || dt <= 0)
        return;
    for (Particle& p : m_particles) {
        p.age += dt;
        p.vel += gravity * p.gravity * dt;
        if (p.drag > 0)
            p.vel *= std::max(0.0, 1.0 - p.drag * dt);
        p.pos += p.vel * dt;
        p.rotation += p.spin * dt;
    }
    m_particles.erase(std::remove_if(m_particles.begin(), m_particles.end(),
                                     [](const Particle& p) { return p.age >= p.life; }),
                      m_particles.end());
}

void ParticleSystem::paint(QPainter& painter, bool screenSpace) const
{
    painter.save();
    painter.setPen(Qt::NoPen);
    for (const Particle& p : m_particles) {
        if (p.screenSpace != screenSpace)
            continue;
        const double t = std::clamp(p.age / p.life, 0.0, 1.0);
        const double size = p.size + (p.endSize - p.size) * t;
        if (size <= 0.05)
            continue;
        QColor c = p.endColor.isValid() ? mix(p.color, p.endColor, t) : p.color;
        if (p.fade)
            c.setAlphaF(float(c.alphaF() * (1.0 - t)));
        if (c.alpha() == 0)
            continue;
        painter.setBrush(c);
        if (p.square) {
            painter.save();
            painter.translate(p.pos);
            painter.rotate(p.rotation);
            painter.drawRect(QRectF(-size / 2, -size / 2, size, size));
            painter.restore();
        } else {
            painter.drawEllipse(p.pos, size / 2, size / 2);
        }
    }
    painter.restore();
}

} // namespace lumen
