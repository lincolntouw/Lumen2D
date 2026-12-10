#pragma once
// AudioMixer: plays sounds for one GameSession (the `Sound` type, api/Sound.cpp).
//
// Sounds are decoded once (loadSound) into SoundClips shared by every voice
// that plays them: .wav by our own decoder (decodeWav), .ogg / .mp3 / .flac by
// Qt Multimedia's QAudioDecoder (FFmpeg). A voice is one playing (or ready to
// play) copy of a clip with its own volume, speed, pan and position. render()
// mixes the voices; a thread of its own feeds that to the speakers through a
// Qt Multimedia QAudioSink, opened the first time something plays. Without
// output (tests, LUMEN_NO_AUDIO=1, no sound device) GameSession calls
// advanceSilently() every frame instead, so sounds still progress and end on
// time.
//
// Thread safety: every public function locks; the output thread calls render().

#include <QHash>
#include <QString>

#include <map>
#include <memory>
#include <mutex>
#include <vector>

namespace lumen {

struct SoundClip
{
    int sampleRate = 44100;
    std::vector<qint16> samples;   // stereo, interleaved (L R L R ...); 16-bit halves the memory of music
    qsizetype frames() const { return qsizetype(samples.size() / 2); }
    double length() const { return sampleRate > 0 ? double(frames()) / sampleRate : 0; }
    float at(size_t i) const { return samples[i] / 32768.0f; }   // -1..1
};

// Reads a sound file: .wav ourselves (PCM 8/16/24/32-bit or 32-bit float, any
// channel count; mono plays on both sides, more than two keep the first two),
// anything else (.ogg, .mp3, .flac) with Qt Multimedia's decoder.
std::shared_ptr<const SoundClip> loadSound(const QString& path, QString* error);
std::shared_ptr<const SoundClip> decodeWav(const QByteArray& data, QString* error);
// Any file Qt Multimedia's decoder (FFmpeg) can read. loadSound uses it for
// everything but .wav; tests call it directly.
std::shared_ptr<const SoundClip> decodeWithQt(const QString& path, QString* error);
// The file extensions loadSound plays.
bool isSoundFile(const QString& path);

class AudioMixer
{
public:
    static constexpr int DefaultRate = 44100;   // until the output device says otherwise

    // output = false: never opens a device (render / advanceSilently by hand).
    explicit AudioMixer(bool output);
    ~AudioMixer();
    AudioMixer(const AudioMixer&) = delete;
    AudioMixer& operator=(const AudioMixer&) = delete;

    bool hasOutput() const { return m_output; }

    // A decoded file, cached by path. Null (and *error) if it can't be read.
    std::shared_ptr<const SoundClip> clip(const QString& absolutePath, QString* error);

    // --- voices ---
    int createVoice(std::shared_ptr<const SoundClip> clip);
    bool hasVoice(int voice) const;
    // Forget the voice once it's quiet (the script dropped its Sound value).
    void release(int voice);

    void play(int voice);     // from the start
    void stop(int voice);     // and back to the start
    void pause(int voice);
    void resume(int voice);

    struct VoiceState
    {
        bool playing = false, paused = false, looped = false;
        double volume = 1, speed = 1, pan = 0;
        double position = 0;   // seconds
        double length = 0;     // seconds
    };
    VoiceState state(int voice) const;
    void setVolume(int voice, double volume);
    void setSpeed(int voice, double speed);
    void setPan(int voice, double pan);
    void setLooped(int voice, bool looped);
    void setPosition(int voice, double seconds);

    void setMasterVolume(double volume);
    double masterVolume() const;
    void setPaused(bool paused);   // the whole game (GameSession::setPaused)
    int playingCount() const;

    // Voices that reached their end since the last call (not looped ones),
    // and released voices that are gone now.
    std::vector<int> takeEnded();
    std::vector<int> takeReleased();

    // Mixes `frames` stereo frames into out (overwritten). The output thread
    // calls it; tests call it to check what would be heard.
    void render(float* out, int frames);
    // No output device: moves every voice on by `seconds` (GameSession, each frame).
    void advanceSilently(double seconds);
    int outputRate() const;
    void setOutputRate(int rate);   // the device's (the output thread sets it)

private:
    struct Voice
    {
        std::shared_ptr<const SoundClip> clip;
        double position = 0;   // frames of the clip
        double volume = 1, speed = 1, pan = 0;
        bool playing = false, paused = false, looped = false, released = false;
    };
    void mixLocked(float* out, int frames);
    void startOutputLocked();
    void collectLocked();   // drop released voices that are quiet

    const bool m_output;
    mutable std::mutex m_mutex;
    std::map<int, Voice> m_voices;
    int m_nextVoice = 1;
    QHash<QString, std::shared_ptr<const SoundClip>> m_clips;
    double m_master = 1;
    int m_rate = DefaultRate;
    bool m_paused = false;
    std::vector<int> m_ended, m_released;
    std::vector<float> m_scratch;

    struct Device;   // the output thread and its QAudioSink (Audio.cpp)
    std::unique_ptr<Device> m_device;
};

} // namespace lumen
