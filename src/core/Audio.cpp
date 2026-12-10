// AudioMixer: decoding, mixing, and output through Qt Multimedia. See Audio.h.

#include "core/Audio.h"

#include <QAudioBuffer>
#include <QAudioDecoder>
#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSink>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QIODevice>
#include <QMediaDevices>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QtEndian>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace lumen {

// ------------------------------------------------------------ WAV files

std::shared_ptr<const SoundClip> decodeWav(const QByteArray& data, QString* error)
{
    auto fail = [error](const QString& why) -> std::shared_ptr<const SoundClip> {
        if (error)
            *error = why;
        return nullptr;
    };
    const auto* bytes = reinterpret_cast<const uchar*>(data.constData());
    const qsizetype size = data.size();
    if (size < 12 || std::memcmp(bytes, "RIFF", 4) != 0 || std::memcmp(bytes + 8, "WAVE", 4) != 0)
        return fail(QStringLiteral("not a WAV file"));

    int format = 0, channels = 0, rate = 0, bits = 0;
    const uchar* pcm = nullptr;
    qsizetype pcmSize = 0;
    for (qsizetype at = 12; at + 8 <= size;) {
        const uchar* chunk = bytes + at;
        const qsizetype length = qFromLittleEndian<quint32>(chunk + 4);
        const qsizetype body = at + 8;
        const qsizetype avail = std::min(length, size - body);   // a cut-off file still plays
        if (std::memcmp(chunk, "fmt ", 4) == 0 && avail >= 16) {
            format = qFromLittleEndian<quint16>(chunk + 8);
            channels = qFromLittleEndian<quint16>(chunk + 10);
            rate = int(qFromLittleEndian<quint32>(chunk + 12));
            bits = qFromLittleEndian<quint16>(chunk + 22);
            if (format == 0xFFFE && avail >= 26)   // WAVE_FORMAT_EXTENSIBLE: the real format is in the GUID
                format = qFromLittleEndian<quint16>(chunk + 8 + 24);
        } else if (std::memcmp(chunk, "data", 4) == 0) {
            pcm = bytes + body;
            pcmSize = avail;
        }
        at = body + length + (length & 1);   // chunks are padded to even sizes
    }
    if (!format)
        return fail(QStringLiteral("the WAV file has no format chunk"));
    if (!pcm)
        return fail(QStringLiteral("the WAV file has no sound data"));
    const bool isFloat = format == 3;
    if (format != 1 && !isFloat)
        return fail(QStringLiteral("compressed WAV files aren't supported (save it as PCM)"));
    if (channels < 1 || rate < 1000 || rate > 384000)
        return fail(QStringLiteral("the WAV file's format is damaged"));
    if (isFloat ? bits != 32 : (bits != 8 && bits != 16 && bits != 24 && bits != 32))
        return fail(QStringLiteral("%1-bit WAV files aren't supported").arg(bits));

    const int bytesPerSample = bits / 8;
    const qsizetype frames = pcmSize / (qsizetype(bytesPerSample) * channels);
    auto clip = std::make_shared<SoundClip>();
    clip->sampleRate = rate;
    clip->samples.resize(size_t(frames) * 2);
    auto to16 = [](float v) { return qint16(std::lround(std::clamp(v, -1.0f, 1.0f) * 32767.0f)); };
    auto sample = [&](const uchar* p) -> float {
        switch (bits) {
        case 8:  return (int(p[0]) - 128) / 128.0f;
        case 16: return qFromLittleEndian<qint16>(p) / 32768.0f;
        case 24: {
            const qint32 v = qint32(quint32(p[0]) << 8 | quint32(p[1]) << 16 | quint32(p[2]) << 24) >> 8;
            return float(v / 8388608.0);
        }
        default:
            if (isFloat) {
                float f;
                std::memcpy(&f, p, 4);   // little-endian on every platform we build for
                return std::isfinite(f) ? std::clamp(f, -1.0f, 1.0f) : 0.0f;
            }
            return float(qFromLittleEndian<qint32>(p) / 2147483648.0);
        }
    };
    for (qsizetype f = 0; f < frames; ++f) {
        const uchar* p = pcm + f * bytesPerSample * channels;
        const float left = sample(p);
        const float right = channels > 1 ? sample(p + bytesPerSample) : left;
        clip->samples[size_t(f) * 2] = to16(left);
        clip->samples[size_t(f) * 2 + 1] = to16(right);
    }
    return clip;
}

bool isSoundFile(const QString& path)
{
    const QString ext = QFileInfo(path).suffix().toLower();
    return ext == "wav" || ext == "ogg" || ext == "mp3" || ext == "flac";
}

namespace {

// One QAudioBuffer, any sample format and channel count, onto the end of clip.
void appendBuffer(SoundClip& clip, const QAudioBuffer& buffer)
{
    const QAudioFormat fmt = buffer.format();
    const int channels = fmt.channelCount();
    const int bytes = fmt.bytesPerSample();
    if (channels < 1 || bytes < 1)
        return;
    const auto* data = buffer.constData<uchar>();
    const qsizetype frames = buffer.frameCount();
    auto sample = [&](const uchar* p) -> qint16 {
        switch (fmt.sampleFormat()) {
        case QAudioFormat::UInt8: return qint16((int(p[0]) - 128) << 8);
        case QAudioFormat::Int16: { qint16 v; std::memcpy(&v, p, 2); return v; }
        case QAudioFormat::Int32: { qint32 v; std::memcpy(&v, p, 4); return qint16(v >> 16); }
        case QAudioFormat::Float: {
            float v;
            std::memcpy(&v, p, 4);
            return std::isfinite(v) ? qint16(std::lround(std::clamp(v, -1.0f, 1.0f) * 32767.0f)) : qint16(0);
        }
        default: return 0;
        }
    };
    clip.samples.reserve(clip.samples.size() + size_t(frames) * 2);
    for (qsizetype f = 0; f < frames; ++f) {
        const uchar* p = data + f * channels * bytes;
        const qint16 left = sample(p);
        clip.samples.push_back(left);
        clip.samples.push_back(channels > 1 ? sample(p + bytes) : left);
    }
}

} // namespace

// .ogg / .mp3 / .flac: QAudioDecoder (FFmpeg) on a thread of its own, so its
// events never run the game's (a nested event loop here could start the next
// frame in the middle of a script). The calling thread just waits.
std::shared_ptr<const SoundClip> decodeWithQt(const QString& path, QString* error)
{
    auto clip = std::make_shared<SoundClip>();
    clip->sampleRate = 0;
    QString failure;
    QThread* thread = QThread::create([&] {
        QAudioDecoder decoder;
        QAudioFormat want;   // ask for 16-bit stereo; appendBuffer copes with anything else
        want.setSampleFormat(QAudioFormat::Int16);
        want.setChannelCount(2);
        decoder.setAudioFormat(want);
        decoder.setSource(QUrl::fromLocalFile(path));
        QEventLoop loop;
        bool done = false;   // finished / error may come during start(), before exec()
        auto finish = [&] { done = true; loop.quit(); };
        // One bufferReady can stand for several buffers: take all there are.
        auto drain = [&] {
            while (decoder.bufferAvailable()) {
                const QAudioBuffer buffer = decoder.read();
                if (!buffer.isValid())
                    break;
                if (clip->sampleRate == 0)
                    clip->sampleRate = buffer.format().sampleRate();
                appendBuffer(*clip, buffer);
            }
        };
        QObject::connect(&decoder, &QAudioDecoder::bufferReady, &loop, drain);
        QObject::connect(&decoder, &QAudioDecoder::finished, &loop, [&] { drain(); finish(); });
        QObject::connect(&decoder, qOverload<QAudioDecoder::Error>(&QAudioDecoder::error), &loop,
                         [&](QAudioDecoder::Error) {
            failure = decoder.errorString();
            if (failure.isEmpty())
                failure = QStringLiteral("it isn't a sound file this computer can read");
            finish();
        });
        if (!decoder.isSupported()) {
            failure = QStringLiteral("this computer can't decode sound files (Qt Multimedia's FFmpeg plugin is missing)");
            return;
        }
        decoder.start();
        QTimer::singleShot(120000, &loop, [&] { failure = QStringLiteral("decoding took too long"); finish(); });
        if (!done)
            loop.exec();
        decoder.stop();
    });
    thread->start();
    thread->wait();
    delete thread;

    if (failure.isEmpty() && (clip->samples.empty() || clip->sampleRate <= 0))
        failure = QStringLiteral("the file has no sound in it");
    if (!failure.isEmpty()) {
        if (error)
            *error = failure;
        return nullptr;
    }
    return clip;
}

std::shared_ptr<const SoundClip> loadSound(const QString& path, QString* error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("can't open the file");
        return nullptr;
    }
    if (file.size() > 512LL * 1024 * 1024) {
        if (error)
            *error = QStringLiteral("the file is too big (over 512 MB)");
        return nullptr;
    }
    if (QFileInfo(path).suffix().compare("wav", Qt::CaseInsensitive) == 0)
        return decodeWav(file.readAll(), error);
    file.close();
    return decodeWithQt(path, error);
}

// ------------------------------------------------------------ output device

namespace {

// What the QAudioSink reads from: whatever the mixer renders, converted to
// the device's sample format.
class MixerSource : public QIODevice
{
public:
    MixerSource(AudioMixer* mixer, const QAudioFormat& format)
        : m_mixer(mixer), m_format(format)
    {
        open(QIODevice::ReadOnly);
    }
    bool isSequential() const override { return true; }
    qint64 bytesAvailable() const override { return 1 << 20; }   // never runs dry

protected:
    qint64 readData(char* data, qint64 maxSize) override
    {
        const int channels = m_format.channelCount();
        const int bytesPerFrame = m_format.bytesPerFrame();
        const int frames = int(std::min<qint64>(maxSize / bytesPerFrame, 1 << 15));
        if (frames <= 0)
            return 0;
        m_mix.resize(size_t(frames) * 2);
        m_mixer->render(m_mix.data(), frames);
        const bool isFloat = m_format.sampleFormat() == QAudioFormat::Float;
        for (int f = 0; f < frames; ++f) {
            for (int c = 0; c < channels; ++c) {
                // Stereo into the first two channels; any others stay silent.
                const float v = c < 2 ? std::clamp(m_mix[size_t(f) * 2 + size_t(c)], -1.0f, 1.0f) : 0.0f;
                char* out = data + qint64(f) * bytesPerFrame + qint64(c) * m_format.bytesPerSample();
                if (isFloat) {
                    std::memcpy(out, &v, 4);
                } else {
                    const qint16 s = qint16(std::lround(v * 32767.0f));
                    std::memcpy(out, &s, 2);
                }
            }
        }
        return qint64(frames) * bytesPerFrame;
    }
    qint64 writeData(const char*, qint64) override { return -1; }

private:
    AudioMixer* m_mixer;
    QAudioFormat m_format;
    std::vector<float> m_mix;
};

} // namespace

// The output: a thread with its own event loop owning the QAudioSink, so a
// busy game thread (a long script) can't starve the speakers.
struct AudioMixer::Device : QThread
{
    AudioMixer* mixer = nullptr;

    void run() override
    {
        const QAudioDevice device = QMediaDevices::defaultAudioOutput();
        if (device.isNull())
            return;   // no speakers: sounds play silently
        QAudioFormat format;
        format.setSampleRate(device.preferredFormat().sampleRate() > 0 ? device.preferredFormat().sampleRate()
                                                                         : AudioMixer::DefaultRate);
        format.setChannelCount(std::max(2, std::min(device.preferredFormat().channelCount(), 8)));
        format.setSampleFormat(QAudioFormat::Float);
        if (!device.isFormatSupported(format))
            format.setSampleFormat(QAudioFormat::Int16);
        if (!device.isFormatSupported(format))
            format = device.preferredFormat();
        if (format.sampleFormat() != QAudioFormat::Float && format.sampleFormat() != QAudioFormat::Int16)
            return;   // unusual device: stay silent rather than make noise
        mixer->setOutputRate(format.sampleRate());

        MixerSource source(mixer, format);
        QAudioSink sink(device, format);
        sink.setBufferSize(format.bytesForDuration(60000));   // 60 ms: low latency, no gaps
        sink.start(&source);
        exec();   // until quit()
        sink.stop();
    }
};

// ------------------------------------------------------------ mixer

AudioMixer::AudioMixer(bool output)
    : m_output(output)
{
}

AudioMixer::~AudioMixer()
{
    std::unique_ptr<Device> device;
    {
        std::lock_guard lock(m_mutex);
        device = std::move(m_device);
    }
    if (device) {   // joins the output thread (which locks m_mutex in render)
        device->quit();
        device->wait();
    }
}

std::shared_ptr<const SoundClip> AudioMixer::clip(const QString& absolutePath, QString* error)
{
    {
        std::lock_guard lock(m_mutex);
        if (const auto it = m_clips.constFind(absolutePath); it != m_clips.constEnd())
            return *it;
    }
    std::shared_ptr<const SoundClip> c = loadSound(absolutePath, error);   // unlocked: may take a while
    if (c) {
        std::lock_guard lock(m_mutex);
        m_clips.insert(absolutePath, c);
    }
    return c;
}

int AudioMixer::createVoice(std::shared_ptr<const SoundClip> clip)
{
    std::lock_guard lock(m_mutex);
    const int id = m_nextVoice++;
    m_voices[id].clip = std::move(clip);
    return id;
}

bool AudioMixer::hasVoice(int voice) const
{
    std::lock_guard lock(m_mutex);
    return m_voices.count(voice) != 0;
}

void AudioMixer::release(int voice)
{
    std::lock_guard lock(m_mutex);
    const auto it = m_voices.find(voice);
    if (it == m_voices.end())
        return;
    it->second.released = true;
    collectLocked();
}

void AudioMixer::collectLocked()
{
    for (auto it = m_voices.begin(); it != m_voices.end();) {
        if (it->second.released && !it->second.playing) {
            m_released.push_back(it->first);
            it = m_voices.erase(it);
        } else {
            ++it;
        }
    }
}

void AudioMixer::startOutputLocked()
{
    if (!m_output || m_device)
        return;
    m_device = std::make_unique<Device>();
    m_device->mixer = this;
    m_device->setObjectName(QStringLiteral("Lumen2D audio"));
    m_device->start(QThread::TimeCriticalPriority);
}

void AudioMixer::play(int voice)
{
    std::lock_guard lock(m_mutex);
    const auto it = m_voices.find(voice);
    if (it == m_voices.end())
        return;
    it->second.position = 0;
    it->second.playing = true;
    it->second.paused = false;
    startOutputLocked();
}

void AudioMixer::stop(int voice)
{
    std::lock_guard lock(m_mutex);
    const auto it = m_voices.find(voice);
    if (it == m_voices.end())
        return;
    it->second.playing = false;
    it->second.paused = false;
    it->second.position = 0;
    collectLocked();
}

void AudioMixer::pause(int voice)
{
    std::lock_guard lock(m_mutex);
    const auto it = m_voices.find(voice);
    if (it != m_voices.end() && it->second.playing)
        it->second.paused = true;
}

void AudioMixer::resume(int voice)
{
    std::lock_guard lock(m_mutex);
    const auto it = m_voices.find(voice);
    if (it == m_voices.end())
        return;
    Voice& v = it->second;
    if (v.playing) {
        v.paused = false;
    } else {   // stopped (or never played): resume from where it is
        v.playing = true;
        v.paused = false;
    }
    startOutputLocked();
}

AudioMixer::VoiceState AudioMixer::state(int voice) const
{
    std::lock_guard lock(m_mutex);
    VoiceState s;
    const auto it = m_voices.find(voice);
    if (it == m_voices.end())
        return s;
    const Voice& v = it->second;
    s.playing = v.playing && !v.paused;
    s.paused = v.paused;
    s.looped = v.looped;
    s.volume = v.volume;
    s.speed = v.speed;
    s.pan = v.pan;
    s.length = v.clip ? v.clip->length() : 0;
    s.position = v.clip && v.clip->sampleRate > 0 ? v.position / v.clip->sampleRate : 0;
    return s;
}

void AudioMixer::setVolume(int voice, double volume)
{
    std::lock_guard lock(m_mutex);
    if (const auto it = m_voices.find(voice); it != m_voices.end())
        it->second.volume = std::clamp(volume, 0.0, 10.0);
}

void AudioMixer::setSpeed(int voice, double speed)
{
    std::lock_guard lock(m_mutex);
    if (const auto it = m_voices.find(voice); it != m_voices.end())
        it->second.speed = std::clamp(speed, 0.01, 100.0);
}

void AudioMixer::setPan(int voice, double pan)
{
    std::lock_guard lock(m_mutex);
    if (const auto it = m_voices.find(voice); it != m_voices.end())
        it->second.pan = std::clamp(pan, -1.0, 1.0);
}

void AudioMixer::setLooped(int voice, bool looped)
{
    std::lock_guard lock(m_mutex);
    if (const auto it = m_voices.find(voice); it != m_voices.end())
        it->second.looped = looped;
}

void AudioMixer::setPosition(int voice, double seconds)
{
    std::lock_guard lock(m_mutex);
    if (const auto it = m_voices.find(voice); it != m_voices.end() && it->second.clip) {
        const SoundClip& c = *it->second.clip;
        it->second.position = std::clamp(seconds * c.sampleRate, 0.0, double(std::max<qsizetype>(0, c.frames() - 1)));
    }
}

void AudioMixer::setMasterVolume(double volume)
{
    std::lock_guard lock(m_mutex);
    m_master = std::clamp(volume, 0.0, 10.0);
}

double AudioMixer::masterVolume() const
{
    std::lock_guard lock(m_mutex);
    return m_master;
}

void AudioMixer::setPaused(bool paused)
{
    std::lock_guard lock(m_mutex);
    m_paused = paused;
}

int AudioMixer::playingCount() const
{
    std::lock_guard lock(m_mutex);
    int n = 0;
    for (const auto& [id, v] : m_voices)
        n += v.playing && !v.paused;
    return n;
}

std::vector<int> AudioMixer::takeEnded()
{
    std::lock_guard lock(m_mutex);
    return std::exchange(m_ended, {});
}

std::vector<int> AudioMixer::takeReleased()
{
    std::lock_guard lock(m_mutex);
    return std::exchange(m_released, {});
}

void AudioMixer::render(float* out, int frames)
{
    std::lock_guard lock(m_mutex);
    mixLocked(out, frames);
}

int AudioMixer::outputRate() const
{
    std::lock_guard lock(m_mutex);
    return m_rate;
}

void AudioMixer::setOutputRate(int rate)
{
    std::lock_guard lock(m_mutex);
    m_rate = std::clamp(rate, 8000, 384000);
}

void AudioMixer::advanceSilently(double seconds)
{
    std::lock_guard lock(m_mutex);
    const int frames = int(std::lround(std::clamp(seconds, 0.0, 1.0) * m_rate));
    if (frames <= 0)
        return;
    m_scratch.resize(size_t(frames) * 2);
    mixLocked(m_scratch.data(), frames);
}

void AudioMixer::mixLocked(float* out, int frames)
{
    std::fill(out, out + size_t(frames) * 2, 0.0f);
    if (m_paused)
        return;
    bool anyEnded = false;
    for (auto& [id, v] : m_voices) {
        if (!v.playing || v.paused || !v.clip || v.clip->frames() == 0)
            continue;
        const SoundClip& c = *v.clip;
        const qint16* s = c.samples.data();
        constexpr float Scale = 1.0f / 32768.0f;
        const qsizetype n = c.frames();
        // Linear interpolation between the clip's frames, at the clip's own
        // rate times the speed (so speed is pitch too, like a record).
        const double step = double(c.sampleRate) / m_rate * v.speed;
        // Pan: the far side fades out, the near side stays at full volume.
        const float gain = float(v.volume * m_master) * Scale;
        const float left = gain * float(std::min(1.0, 1.0 - v.pan));
        const float right = gain * float(std::min(1.0, 1.0 + v.pan));
        double pos = v.position;
        for (int f = 0; f < frames; ++f) {
            if (pos >= double(n)) {
                if (v.looped) {
                    pos = std::fmod(pos, double(n));
                } else {
                    v.playing = false;
                    pos = 0;
                    m_ended.push_back(id);
                    anyEnded = true;
                    break;
                }
            }
            const qsizetype i = qsizetype(pos);
            const float t = float(pos - double(i));
            const qsizetype j = i + 1 < n ? i + 1 : (v.looped ? 0 : i);
            out[f * 2] += left * (s[i * 2] + (s[j * 2] - s[i * 2]) * t);
            out[f * 2 + 1] += right * (s[i * 2 + 1] + (s[j * 2 + 1] - s[i * 2 + 1]) * t);
            pos += step;
        }
        v.position = pos;
    }
    if (anyEnded)
        collectLocked();
}

} // namespace lumen
