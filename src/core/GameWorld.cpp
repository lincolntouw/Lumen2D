#include "core/GameWorld.h"

#include <cmath>

#include <algorithm>

namespace lumen {

QString textAlignName(TextAlign a, bool horizontal)
{
    switch (a) {
    case TextAlign::Start: return horizontal ? QStringLiteral("left") : QStringLiteral("top");
    case TextAlign::End:   return horizontal ? QStringLiteral("right") : QStringLiteral("bottom");
    default:               return QStringLiteral("center");
    }
}

bool parseTextAlign(const QString& name, bool horizontal, TextAlign* out)
{
    const QString n = name.trimmed().toLower();
    if (n == "center" || n == "centre" || n == "middle") { *out = TextAlign::Center; return true; }
    if (n == (horizontal ? "left" : "top"))     { *out = TextAlign::Start; return true; }
    if (n == (horizontal ? "right" : "bottom")) { *out = TextAlign::End; return true; }
    return false;
}

QString textAlignChoices(bool horizontal)
{
    return horizontal ? QStringLiteral("left, center or right") : QStringLiteral("top, center or bottom");
}

Entity& GameWorld::spawn()
{
    const int id = m_nextId++;
    Entity& e = m_entities[id];
    e.id = id;
    return e;
}

Entity* GameWorld::find(int id)
{
    auto it = m_entities.find(id);
    return it == m_entities.end() ? nullptr : &it->second;
}

Entity* GameWorld::findByName(const QString& name)
{
    for (auto& [id, e] : m_entities)
        if (e.name == name)
            return &e;
    return nullptr;
}

bool GameWorld::destroy(int id)
{
    if (!m_entities.count(id))
        return false;
    for (const Entity* child : children(id))
        destroy(child->id);
    m_entities.erase(id);
    return true;
}

std::vector<const Entity*> GameWorld::children(int id) const
{
    std::vector<const Entity*> out;
    if (id == 0)
        return out;
    for (const auto& [childId, e] : m_entities)
        if (e.parent == id)
            out.push_back(&e);
    return out;
}

bool GameWorld::isAncestor(int ancestor, int id) const
{
    for (int guard = 0; guard < 100000; ++guard) {   // guard: never loop forever on bad data
        auto it = m_entities.find(id);
        if (it == m_entities.end() || it->second.parent == 0)
            return false;
        id = it->second.parent;
        if (id == ancestor)
            return true;
    }
    return false;
}

bool GameWorld::setParent(int id, int parent)
{
    Entity* e = find(id);
    if (!e || id == parent || (parent && (!find(parent) || isAncestor(id, parent))))
        return false;
    e->parent = parent;
    return true;
}

void GameWorld::clear()
{
    m_entities.clear();
    // m_nextId keeps counting: an id is never reused, so physics bodies and
    // touch handlers of cleared entities can't end up on new ones.
    camera = {};
    zoom = 1.0;
    cameraRig = {};
    gravity = {};
    particles.clear();
    fallenHeight.reset();
}

void GameWorld::animate(double dt)
{
    for (auto& [id, e] : m_entities) {
        SpriteAnimation& a = e.animation;
        if (!a.playing || a.frames.isEmpty())
            continue;
        a.time += dt;
        const int count = int(a.frames.size());
        int step = int(std::floor(a.time * std::max(0.0, a.fps) + 1e-6));   // 6 x 1/60 is 0.0999...
        if (step >= count && !a.loop) {
            step = count - 1;
            a.playing = false;   // stays on the last frame
        }
        e.frame = a.frames[step % count];
    }
}

int GameWorld::destroyFallen()
{
    if (!fallenHeight)
        return 0;
    std::vector<int> fallen;
    for (const auto& [id, e] : m_entities)
        if ((e.physics || e.anchored) && !e.screenSpace && !e.folder && e.y > *fallenHeight)
            fallen.push_back(id);
    int n = 0;
    for (int id : fallen)
        n += destroy(id) ? 1 : 0;   // false: already gone with its parent
    return n;
}

std::vector<const Entity*> GameWorld::drawOrder() const
{
    std::vector<const Entity*> out;
    out.reserve(m_entities.size());
    for (const auto& [id, e] : m_entities)
        if (!e.folder)
            out.push_back(&e);
    if (ySort) {
        std::stable_sort(out.begin(), out.end(), [](const Entity* a, const Entity* b) {
            if (a->z != b->z)
                return a->z < b->z;
            if (a->screenSpace || b->screenSpace)
                return false;
            return a->y + a->h < b->y + b->h;
        });
    } else {
        std::stable_sort(out.begin(), out.end(), [](const Entity* a, const Entity* b) { return a->z < b->z; });
    }
    return out;
}

} // namespace lumen
