#pragma once
// Particles: bursts of little dots or squares (coins, hits, sparks, confetti).
// They aren't entities: no physics, no scripts, no ids, just positions that
// fly, fall, shrink and fade, so thousands of them are cheap. Made by
// world.burst / entity:burst (api/World.cpp), moved by GameSession every
// frame, drawn by GameView on top of the world (screenSpace ones over the HUD).

#include <QColor>
#include <QList>
#include <QPointF>

#include <vector>

class QPainter;

namespace lumen {

struct BurstOptions
{
    QPointF at;
    int count = 20;
    QList<QColor> colors{QColor("#ffd54f")};   // each particle picks one
    QColor endColor;                 // invalid = keep its colour
    double speed = 180;              // pixels/second (each 40%..100% of it)
    double angle = -90;              // degrees, clockwise from right; -90 = up
    double spread = 360;             // degrees around `angle`; 360 = every way
    double life = 0.6;               // seconds (each 60%..100% of it)
    double size = 6, endSize = 0;    // pixels, at the start and at the end
    double gravity = 1;              // times the world gravity
    double drag = 0;                 // 0 = keeps its speed, 3 = slows down fast
    bool square = false;             // squares (spinning) instead of dots
    bool fade = true;                // fades out over its life
    bool screenSpace = false;        // window pixels (HUD), like screenSpace entities
};

class ParticleSystem
{
public:
    static constexpr int MaxParticles = 20000;   // the oldest go first past this

    int burst(const BurstOptions& options);      // returns how many were made
    void update(double dt, QPointF gravity);
    // The painter must be in world coordinates (screenSpace = false) or
    // window pixels (screenSpace = true).
    void paint(QPainter& p, bool screenSpace) const;
    int count() const { return int(m_particles.size()); }
    void clear() { m_particles.clear(); }

private:
    struct Particle
    {
        QPointF pos, vel;
        double age = 0, life = 1;
        double size = 6, endSize = 0;
        double gravity = 1, drag = 0;
        double rotation = 0, spin = 0;
        QColor color, endColor;
        bool square = false, fade = true, screenSpace = false;
    };
    std::vector<Particle> m_particles;
};

} // namespace lumen
