// Sound type: playing .wav, .ogg, .mp3 and .flac files (AudioMixer, core/Audio.h).
//
//   local music = Sound.new("assets/music.wav", { looped = true, volume = 0.5 })
//   music:play()
//   Sound.play("assets/coin.wav", { speed = 1.2 })     -- fire and forget
//   music.ended:connect(function() ... end)            -- not for looped sounds
//
// A Sound value owns one AudioMixer voice. When the script lets go of it (it's
// garbage collected), the voice is released once it has finished playing, so
// Sound.play(...) one-shots clean up after themselves.

#include "core/api/ApiCommon.h"

#include "core/Audio.h"
#include "core/GameSession.h"

#include <QDir>
#include <QFileInfo>

#include <cstring>
#include <memory>
#include <new>

namespace lumen::api {
namespace {

constexpr const char* SoundMeta = "Lumen.Sound";

struct SoundHandle
{
    std::weak_ptr<AudioMixer> mixer;
    int voice = 0;
    QString file;   // as the script gave it
};

void destroyHandle(lua_State*, void* p)
{
    auto* h = static_cast<SoundHandle*>(p);
    if (const auto mixer = h->mixer.lock())
        mixer->release(h->voice);
    h->~SoundHandle();
}

AudioMixer& mixer(lua_State* L)
{
    AudioMixer* m = runtime(L)->session()->audio();
    if (!m)
        luaL_error(L, "sounds can only be used while the game runs");
    return *m;
}

SoundHandle& checkHandle(lua_State* L, int idx)
{
    return *static_cast<SoundHandle*>(luaL_checkudata(L, idx, SoundMeta));
}

// The voice of the Sound at idx, in this game's mixer.
std::pair<AudioMixer*, int> checkSound(lua_State* L, int idx)
{
    SoundHandle& h = checkHandle(L, idx);
    const auto m = h.mixer.lock();
    if (!m || m.get() != runtime(L)->session()->audio())
        luaL_error(L, "this Sound belongs to a game that has stopped");
    return {m.get(), h.voice};
}

void setSoundField(lua_State* L, AudioMixer& m, int voice, const char* key, int v)
{
    auto is = [key](const char* k) { return std::strcmp(key, k) == 0; };
    auto number = [&](double lo, double hi) {
        const double d = luaL_checknumber(L, v);
        if (!(d >= lo && d <= hi))
            luaL_error(L, "Sound.%s must be from %g to %g (got %f)", key, lo, hi, d);
        return d;
    };
    if (is("volume"))             m.setVolume(voice, number(0, 10));
    else if (is("speed"))         m.setSpeed(voice, number(0.01, 100));
    else if (is("pan"))           m.setPan(voice, number(-1, 1));
    else if (is("looped"))        m.setLooped(voice, lua_toboolean(L, v));
    else if (is("timePosition"))  m.setPosition(voice, number(0, 1e9));
    else if (is("playing") || is("paused") || is("length") || is("file") || is("ended"))
        luaL_error(L, "Sound.%s is read-only", key);
    else
        luaL_error(L, "Sound has no property '%s'", key);
}

// Makes a Sound for `path` (relative to the project folder) and applies the
// options table at optsIdx (may be none / nil). Leaves it on the stack.
void newSound(lua_State* L, int pathIdx, int optsIdx)
{
    // Options left out: make the slot nil, so the Sound pushed below doesn't land there.
    if (lua_gettop(L) < optsIdx)
        lua_settop(L, optsIdx);
    const QString file = checkQString(L, pathIdx);
    AudioMixer& m = mixer(L);
    const QString path = QDir(runtime(L)->projectRoot()).filePath(file);
    if (!isSoundFile(file)) {
        const QByteArray f = file.toUtf8();
        luaL_error(L, "can't play '%s': use a .wav, .ogg, .mp3 or .flac file", f.constData());
    }
    QString error;
    auto clip = m.clip(path, &error);
    if (!clip) {
        const QByteArray f = file.toUtf8(), e = error.toUtf8();
        luaL_error(L, "can't play '%s': %s", f.constData(), e.constData());
    }
    const int voice = m.createVoice(std::move(clip));

    void* mem = lua_newuserdatadtor(L, sizeof(SoundHandle), destroyHandle);
    auto* h = new (mem) SoundHandle;
    h->mixer = runtime(L)->session()->audioShared();
    h->voice = voice;
    h->file = file;
    luaL_getmetatable(L, SoundMeta);
    lua_setmetatable(L, -2);

    if (!lua_isnoneornil(L, optsIdx)) {
        luaL_checktype(L, optsIdx, LUA_TTABLE);
        lua_pushnil(L);
        while (lua_next(L, optsIdx)) {
            if (lua_type(L, -2) != LUA_TSTRING)
                luaL_error(L, "Sound options: keys must be property names");
            setSoundField(L, m, voice, lua_tostring(L, -2), lua_gettop(L));
            lua_pop(L, 1);
        }
    }
}

// Sound.new(path, options?) -> Sound (not playing yet)
int soundNew(lua_State* L)
{
    newSound(L, 1, 2);
    return 1;
}

// Sound.play(path, options?) -> Sound: plays it right away.
int soundPlayFile(lua_State* L)
{
    newSound(L, 1, 2);
    const auto [m, voice] = checkSound(L, -1);
    m->play(voice);
    return 1;
}

int soundSetMasterVolume(lua_State* L)
{
    const double v = luaL_checknumber(L, 1);
    if (!(v >= 0 && v <= 10))
        luaL_error(L, "setMasterVolume: from 0 to 10 (got %f)", v);
    mixer(L).setMasterVolume(v);
    return 0;
}

int soundGetMasterVolume(lua_State* L)
{
    lua_pushnumber(L, mixer(L).masterVolume());
    return 1;
}

int soundPlay(lua_State* L)   { const auto [m, v] = checkSound(L, 1); m->play(v);   return 0; }
int soundStop(lua_State* L)   { const auto [m, v] = checkSound(L, 1); m->stop(v);   return 0; }
int soundPause(lua_State* L)  { const auto [m, v] = checkSound(L, 1); m->pause(v);  return 0; }
int soundResume(lua_State* L) { const auto [m, v] = checkSound(L, 1); m->resume(v); return 0; }

int soundIndex(lua_State* L)
{
    const char* key = luaL_checkstring(L, 2);
    auto is = [key](const char* k) { return std::strcmp(key, k) == 0; };
    static const luaL_Reg methods[] = {
        {"play", soundPlay}, {"stop", soundStop}, {"pause", soundPause}, {"resume", soundResume},
        {nullptr, nullptr},
    };
    for (const luaL_Reg* m = methods; m->name; ++m)
        if (is(m->name)) {
            lua_pushcfunction(L, m->func, m->name);
            return 1;
        }
    if (is("file")) {
        pushString(L, checkHandle(L, 1).file);
        return 1;
    }
    const auto [m, voice] = checkSound(L, 1);
    if (is("ended")) {
        pushSignal(L, runtime(L)->signalFor(SignalOwner::Sound, voice, SignalEvent::Ended));
        return 1;
    }
    const AudioMixer::VoiceState s = m->state(voice);
    if (is("volume"))             lua_pushnumber(L, s.volume);
    else if (is("speed"))         lua_pushnumber(L, s.speed);
    else if (is("pan"))           lua_pushnumber(L, s.pan);
    else if (is("looped"))        lua_pushboolean(L, s.looped);
    else if (is("timePosition"))  lua_pushnumber(L, s.position);
    else if (is("length"))        lua_pushnumber(L, s.length);
    else if (is("playing"))       lua_pushboolean(L, s.playing);
    else if (is("paused"))        lua_pushboolean(L, s.paused);
    else                          luaL_error(L, "Sound has no property '%s'", key);
    return 1;
}

int soundNewIndex(lua_State* L)
{
    const auto [m, voice] = checkSound(L, 1);
    setSoundField(L, *m, voice, luaL_checkstring(L, 2), 3);
    return 0;
}

int soundToString(lua_State* L)
{
    const QByteArray f = checkHandle(L, 1).file.toUtf8();
    lua_pushfstring(L, "Sound(%s)", f.constData());
    return 1;
}

} // namespace

void registerSound(lua_State* L)
{
    luaL_newmetatable(L, SoundMeta);
    lua_pushcfunction(L, soundIndex, "__index");
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, soundNewIndex, "__newindex");
    lua_setfield(L, -2, "__newindex");
    lua_pushcfunction(L, soundToString, "__tostring");
    lua_setfield(L, -2, "__tostring");
    lua_pushstring(L, "Sound");
    lua_setfield(L, -2, "__type");
    lua_pop(L, 1);

    static const luaL_Reg lib[] = {
        {"new", soundNew},
        {"play", soundPlayFile},
        {"setMasterVolume", soundSetMasterVolume},
        {"getMasterVolume", soundGetMasterVolume},
        {nullptr, nullptr},
    };
    luaL_register(L, "Sound", lib);
    lua_pop(L, 1);
}

} // namespace lumen::api
