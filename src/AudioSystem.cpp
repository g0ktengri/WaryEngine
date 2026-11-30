#include "AudioSystem.h"
#include "Logger.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <limits>
#include <system_error>

namespace fs = std::filesystem;

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

struct XorShift32 {
    std::uint32_t state = 0x9E3779B9u;

    explicit XorShift32(std::uint32_t seed) : state(seed != 0u ? seed : 0x9E3779B9u) {}

    float NextSigned() {
        std::uint32_t x = state;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        state = x;
        // Map uint32 to [-1.0f, 1.0f]
        return (static_cast<float>(x & 0x00FFFFFFu) / 8388607.5f) - 1.0f;
    }
};

float SoftClip(float s) {
    constexpr float kThreshold = 0.80f;
    constexpr float kHeadroom = 1.0f - kThreshold;
    const float a = std::fabs(s);
    if (a <= kThreshold) {
        return s;
    }
    const float shaped = kThreshold + kHeadroom * std::tanh((a - kThreshold) / kHeadroom);
    return std::clamp(s < 0.0f ? -shaped : shaped, -1.0f, 1.0f);
}

float TriangleWave(float phase) {
    const float p = std::fmod(phase / kTwoPi, 1.0f);
    const float wrapped = (p < 0.0f) ? (p + 1.0f) : p;
    return 4.0f * std::fabs(wrapped - 0.5f) - 1.0f;
}

std::string ToLowerCopy(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

// Applies short click-free fade-in / fade-out and normalizes peak amplitude if needed.
void FinalizeClipSamples(std::vector<float>& samples,
                         std::size_t frameCount,
                         float targetPeak,
                         float fadeInSec = 0.002f,
                         float fadeOutSec = 0.008f) {
    if (frameCount == 0 || samples.size() < frameCount * 2) {
        return;
    }

    const std::size_t fadeInFrames = std::min(
        frameCount / 2,
        static_cast<std::size_t>(std::max(1.0f, fadeInSec * static_cast<float>(AudioSystem::kSampleRate))));
    const std::size_t fadeOutFrames = std::min(
        frameCount / 2,
        static_cast<std::size_t>(std::max(1.0f, fadeOutSec * static_cast<float>(AudioSystem::kSampleRate))));

    for (std::size_t i = 0; i < fadeInFrames; ++i) {
        const float g = static_cast<float>(i) / static_cast<float>(fadeInFrames);
        samples[i * 2] *= g;
        samples[i * 2 + 1] *= g;
    }
    for (std::size_t i = 0; i < fadeOutFrames; ++i) {
        const std::size_t idx = frameCount - 1 - i;
        const float g = static_cast<float>(i) / static_cast<float>(fadeOutFrames);
        samples[idx * 2] *= g;
        samples[idx * 2 + 1] *= g;
    }

    float peak = 0.0f;
    for (float v : samples) {
        peak = std::max(peak, std::fabs(v));
    }
    if (peak > 1e-5f && targetPeak > 0.0f) {
        const float scale = targetPeak / peak;
        for (float& v : samples) {
            v *= scale;
        }
    }
}

template <typename SynthFn>
std::vector<float> RenderStereoSynth(float durationSec,
                                     std::size_t& outFrameCount,
                                     float targetPeak,
                                     SynthFn&& fn,
                                     float fadeInSec = 0.002f,
                                     float fadeOutSec = 0.010f) {
    const float sr = static_cast<float>(AudioSystem::kSampleRate);
    outFrameCount = static_cast<std::size_t>(std::max(1.0f, std::round(durationSec * sr)));
    std::vector<float> samples(outFrameCount * 2, 0.0f);
    for (std::size_t i = 0; i < outFrameCount; ++i) {
        const float t = static_cast<float>(i) / sr;
        const float u = static_cast<float>(i) / static_cast<float>(outFrameCount);
        float sL = 0.0f;
        float sR = 0.0f;
        fn(i, t, u, sL, sR);
        samples[i * 2] = sL;
        samples[i * 2 + 1] = sR;
    }
    FinalizeClipSamples(samples, outFrameCount, targetPeak, fadeInSec, fadeOutSec);
    return samples;
}

} // namespace

AudioSystem::AudioSystem() = default;

AudioSystem::~AudioSystem() {
    Shutdown();
}

bool AudioSystem::Init() {
    if (m_initialized) {
        Shutdown();
    }

    EnsureProceduralClips();
    RefreshClips("assets/audio");

    bool sdlAudioReady = (SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO) != 0;
    bool weInitAudio = false;
    if (!sdlAudioReady) {
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) == 0) {
            sdlAudioReady = true;
            weInitAudio = true;
        } else {
            Logger::Warn(std::string("AudioSystem: SDL_INIT_AUDIO unavailable, using silent fallback (") +
                         SDL_GetError() + ")");
        }
    }

    SDL_AudioDeviceID openedDevice = 0;
    if (sdlAudioReady) {
        SDL_AudioSpec desired{};
        SDL_AudioSpec obtained{};
        desired.freq = kSampleRate;
        desired.format = AUDIO_F32SYS;
        desired.channels = kChannels;
        desired.samples = kBufferSamples;
        desired.callback = &AudioSystem::AudioCallback;
        desired.userdata = this;

        openedDevice = SDL_OpenAudioDevice(nullptr, 0, &desired, &obtained, 0);
        if (openedDevice == 0) {
            Logger::Warn(std::string("AudioSystem: no audio output device available, using silent fallback (") +
                         SDL_GetError() + ")");
        }
    }

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_deviceId = openedDevice;
        m_deviceOpen = (openedDevice != 0);
        m_initializedSdlAudio = weInitAudio;
        m_initialized = true;
    }

    if (openedDevice != 0) {
        SDL_PauseAudioDevice(openedDevice, 0);
        Logger::Info("AudioSystem initialized (44100 Hz F32 stereo, " +
                     std::to_string(m_clipList.size()) + " clips loaded)");
        return true;
    }

    Logger::Info("AudioSystem initialized in silent fallback mode (" +
                 std::to_string(m_clipList.size()) + " clips registered)");
    return false;
}

void AudioSystem::Shutdown() {
    SDL_AudioDeviceID devToClose = 0;
    bool quitSdlAudio = false;

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        devToClose = m_deviceId;
        m_deviceId = 0;
        m_deviceOpen = false;
        quitSdlAudio = m_initializedSdlAudio;
        m_initializedSdlAudio = false;
        for (auto& voice : m_voices) {
            voice = Voice{};
        }
    }

    // Close the SDL audio device WITHOUT holding m_mutex so any active callback thread exits cleanly.
    if (devToClose != 0) {
        if ((SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO) != 0) {
            SDL_PauseAudioDevice(devToClose, 1);
            SDL_CloseAudioDevice(devToClose);
        }
    }
    if (quitSdlAudio && (SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO) != 0) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
    }

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_clips.clear();
        m_clipInfos.clear();
        m_clipList.clear();
        m_initialized = false;
    }
}

void AudioSystem::EnsureProceduralClips() {
    if (m_proceduralBuilt) {
        return;
    }

    auto registerProc = [this](const std::string& name, std::vector<float>&& samples, std::size_t frameCount) {
        auto buf = std::make_shared<ClipBuffer>();
        buf->samples = std::move(samples);
        buf->frameCount = frameCount;

        AudioClipInfo info;
        info.name = name;
        info.durationSec = static_cast<float>(frameCount) / static_cast<float>(kSampleRate);
        info.procedural = true;
        info.path.clear();

        m_proceduralClips[name] = ClipEntry{std::move(buf), std::move(info)};
    };

    const float dt = 1.0f / static_cast<float>(kSampleRate);

    // 1. "jump" — crisp rising pitch chirp with soft envelope
    {
        std::size_t frames = 0;
        float phase = 0.0f;
        auto samples = RenderStereoSynth(
            0.18f, frames, 0.85f,
            [&](std::size_t, float t, float u, float& sL, float& sR) {
                const float freq = 260.0f * std::pow(2.85f, std::pow(u, 0.75f));
                phase += kTwoPi * freq * dt;
                const float env = (1.0f - std::exp(-t * 140.0f)) * std::exp(-t * 11.5f);
                const float sig = (0.72f * std::sin(phase) + 0.28f * TriangleWave(phase * 2.0f)) * env;
                sL = sig;
                sR = sig;
            },
            0.003f, 0.014f);
        registerProc("jump", std::move(samples), frames);
    }

    // 2. "coin" — bright two-note arcade chime B5 (987.77 Hz) -> E6 (1318.51 Hz)
    {
        std::size_t frames = 0;
        float phaseL = 0.0f;
        float phaseR = 0.0f;
        auto samples = RenderStereoSynth(
            0.34f, frames, 0.82f,
            [&](std::size_t, float t, float, float& sL, float& sR) {
                const bool secondNote = (t >= 0.082f);
                const float baseFreq = secondNote ? 1318.51f : 987.77f;
                const float localT = secondNote ? (t - 0.082f) : t;
                phaseL += kTwoPi * baseFreq * dt;
                phaseR += kTwoPi * (baseFreq * 1.0025f) * dt;
                const float env = (1.0f - std::exp(-localT * 260.0f)) *
                                  std::exp(-localT * (secondNote ? 10.5f : 7.0f));
                const float overtoneEnv = std::exp(-localT * 22.0f);
                sL = (0.76f * std::sin(phaseL) + 0.19f * std::sin(phaseL * 2.0f) * overtoneEnv +
                      0.05f * std::sin(phaseL * 3.0f) * overtoneEnv) * env;
                sR = (0.76f * std::sin(phaseR) + 0.19f * std::sin(phaseR * 2.0f) * overtoneEnv +
                      0.05f * std::sin(phaseR * 3.0f) * overtoneEnv) * env;
            },
            0.0015f, 0.020f);
        registerProc("coin", std::move(samples), frames);
    }

    // 3. "bounce" — elastic spring boing pitch bend
    {
        std::size_t frames = 0;
        float phase = 0.0f;
        auto samples = RenderStereoSynth(
            0.28f, frames, 0.85f,
            [&](std::size_t, float t, float u, float& sL, float& sR) {
                const float bend = 165.0f + 265.0f * (1.0f - std::exp(-u * 4.5f));
                const float vibrato = 48.0f * std::sin(kTwoPi * 24.0f * t) * std::exp(-t * 6.0f);
                const float freq = std::max(80.0f, bend + vibrato);
                phase += kTwoPi * freq * dt;
                const float env = (1.0f - std::exp(-t * 180.0f)) * std::exp(-t * 7.2f);
                const float sig = (0.75f * std::sin(phase) + 0.25f * std::sin(phase * 2.0f) * std::exp(-t * 9.0f)) * env;
                sL = sig;
                sR = sig;
            },
            0.002f, 0.018f);
        registerProc("bounce", std::move(samples), frames);
    }

    // 4. "hit" — short filtered noise + low thump
    {
        std::size_t frames = 0;
        float phase = 0.0f;
        float lpL = 0.0f;
        float lpR = 0.0f;
        XorShift32 rngL(0x13572468u);
        XorShift32 rngR(0x24681357u);
        auto samples = RenderStereoSynth(
            0.16f, frames, 0.88f,
            [&](std::size_t, float t, float, float& sL, float& sR) {
                const float thumpFreq = 46.0f + 135.0f * std::exp(-t * 42.0f);
                phase += kTwoPi * thumpFreq * dt;
                const float thump = std::sin(phase) * std::exp(-t * 24.0f);

                const float cutoff = 2200.0f * std::exp(-t * 18.0f) + 220.0f;
                const float alpha = std::clamp(kTwoPi * cutoff * dt / (1.0f + kTwoPi * cutoff * dt), 0.01f, 0.95f);
                lpL += alpha * (rngL.NextSigned() - lpL);
                lpR += alpha * (rngR.NextSigned() - lpR);
                const float noiseEnv = std::exp(-t * 30.0f);

                sL = 0.72f * thump + 0.52f * lpL * noiseEnv;
                sR = 0.72f * thump + 0.52f * lpR * noiseEnv;
            },
            0.001f, 0.012f);
        registerProc("hit", std::move(samples), frames);
    }

    // 5. "victory" — warm ascending major arpeggio C5-E5-G5-C6
    {
        std::size_t frames = 0;
        constexpr float kNotes[4] = {523.25f, 659.25f, 783.99f, 1046.50f};
        constexpr float kStarts[4] = {0.00f, 0.105f, 0.210f, 0.315f};
        constexpr float kDecays[4] = {9.0f, 9.0f, 8.5f, 5.2f};
        auto samples = RenderStereoSynth(
            0.74f, frames, 0.84f,
            [&](std::size_t, float t, float, float& sL, float& sR) {
                float accL = 0.0f;
                float accR = 0.0f;
                for (int n = 0; n < 4; ++n) {
                    if (t < kStarts[n]) {
                        continue;
                    }
                    const float lt = t - kStarts[n];
                    const float env = (1.0f - std::exp(-lt * 160.0f)) * std::exp(-lt * kDecays[n]);
                    const float fL = kNotes[n];
                    const float fR = kNotes[n] * 1.003f;
                    const float wL = 0.72f * std::sin(kTwoPi * fL * lt) +
                                     0.20f * std::sin(kTwoPi * fL * 2.0f * lt) * std::exp(-lt * 10.0f) +
                                     0.08f * TriangleWave(kTwoPi * fL * lt);
                    const float wR = 0.72f * std::sin(kTwoPi * fR * lt) +
                                     0.20f * std::sin(kTwoPi * fR * 2.0f * lt) * std::exp(-lt * 10.0f) +
                                     0.08f * TriangleWave(kTwoPi * fR * lt);
                    accL += wL * env;
                    accR += wR * env;
                }
                sL = accL;
                sR = accR;
            },
            0.002f, 0.035f);
        registerProc("victory", std::move(samples), frames);
    }

    // 6. "explosion" — low rumble + decaying noise burst
    {
        std::size_t frames = 0;
        float rumblePhase = 0.0f;
        float lpL = 0.0f;
        float lpR = 0.0f;
        XorShift32 rngL(0xCAFEBABEu);
        XorShift32 rngR(0xDEADBEEFu);
        auto samples = RenderStereoSynth(
            0.65f, frames, 0.90f,
            [&](std::size_t, float t, float, float& sL, float& sR) {
                const float subFreq = 26.0f + 46.0f * std::exp(-t * 9.0f);
                rumblePhase += kTwoPi * subFreq * dt;
                const float rumble = std::sin(rumblePhase) * std::exp(-t * 4.2f);

                const float cutoff = 2800.0f * std::exp(-t * 7.5f) + 140.0f;
                const float alpha = std::clamp(kTwoPi * cutoff * dt / (1.0f + kTwoPi * cutoff * dt), 0.005f, 0.95f);
                lpL += alpha * (rngL.NextSigned() - lpL);
                lpR += alpha * (rngR.NextSigned() - lpR);
                const float noiseEnv = (1.0f - std::exp(-t * 220.0f)) * std::exp(-t * 5.0f);

                // Subtle crackle transient at onset
                const float punch = std::exp(-t * 36.0f) * 0.35f;
                sL = 0.55f * rumble + (0.70f * noiseEnv + punch) * lpL;
                sR = 0.55f * rumble + (0.70f * noiseEnv + punch) * lpR;
            },
            0.0015f, 0.040f);
        registerProc("explosion", std::move(samples), frames);
    }

    // 7. "laser" — fast downward FM sweep
    {
        std::size_t frames = 0;
        float carrierPhase = 0.0f;
        float modPhase = 0.0f;
        auto samples = RenderStereoSynth(
            0.20f, frames, 0.82f,
            [&](std::size_t, float t, float u, float& sL, float& sR) {
                const float carrierFreq = 1480.0f * std::pow(0.11f, std::pow(u, 0.65f));
                const float modFreq = 360.0f * std::pow(0.22f, u);
                const float modIndex = 2.6f * std::exp(-t * 10.0f);
                carrierPhase += kTwoPi * carrierFreq * dt;
                modPhase += kTwoPi * modFreq * dt;
                const float env = (1.0f - std::exp(-t * 240.0f)) * std::exp(-t * 11.0f);
                const float fm = std::sin(carrierPhase + modIndex * std::sin(modPhase));
                sL = fm * env;
                sR = fm * env;
            },
            0.0015f, 0.014f);
        registerProc("laser", std::move(samples), frames);
    }

    // 8. "click" — subtle UI tick
    {
        std::size_t frames = 0;
        float phase = 0.0f;
        auto samples = RenderStereoSynth(
            0.026f, frames, 0.58f,
            [&](std::size_t, float t, float, float& sL, float& sR) {
                const float freq = 1650.0f + 550.0f * std::exp(-t * 280.0f);
                phase += kTwoPi * freq * dt;
                const float env = (1.0f - std::exp(-t * 1200.0f)) * std::exp(-t * 190.0f);
                const float sig = (0.80f * std::sin(phase) + 0.20f * std::sin(phase * 2.15f)) * env;
                sL = sig;
                sR = sig;
            },
            0.0008f, 0.004f);
        registerProc("click", std::move(samples), frames);
    }

    // 9. "step" — soft footstep tap
    {
        std::size_t frames = 0;
        float phase = 0.0f;
        float lp = 0.0f;
        XorShift32 rng(0x57E0F00Du);
        auto samples = RenderStereoSynth(
            0.075f, frames, 0.66f,
            [&](std::size_t, float t, float, float& sL, float& sR) {
                const float thudFreq = 72.0f + 78.0f * std::exp(-t * 55.0f);
                phase += kTwoPi * thudFreq * dt;
                const float thud = std::sin(phase) * std::exp(-t * 48.0f);

                const float alpha = 0.08f;
                lp += alpha * (rng.NextSigned() - lp);
                const float tap = lp * std::exp(-t * 62.0f);
                const float sig = 0.68f * thud + 0.45f * tap;
                sL = sig;
                sR = sig;
            },
            0.002f, 0.010f);
        registerProc("step", std::move(samples), frames);
    }

    // 10. "chime" — gentle ambient bell tone
    {
        std::size_t frames = 0;
        auto samples = RenderStereoSynth(
            0.85f, frames, 0.72f,
            [&](std::size_t, float t, float, float& sL, float& sR) {
                constexpr float f0 = 880.0f;
                const float atk = 1.0f - std::exp(-t * 95.0f);
                const float e1 = atk * std::exp(-t * 3.8f);
                const float e2 = atk * std::exp(-t * 6.5f);
                const float e3 = atk * std::exp(-t * 10.5f);
                const float eSub = atk * std::exp(-t * 4.5f);

                sL = 0.56f * std::sin(kTwoPi * f0 * t) * e1 +
                     0.20f * std::sin(kTwoPi * (f0 * 2.0f) * t) * e2 +
                     0.10f * std::sin(kTwoPi * (f0 * 2.756f) * t) * e3 +
                     0.18f * std::sin(kTwoPi * (f0 * 0.5f) * t) * eSub;
                sR = 0.56f * std::sin(kTwoPi * (f0 * 1.0022f) * t) * e1 +
                     0.20f * std::sin(kTwoPi * (f0 * 2.003f) * t) * e2 +
                     0.10f * std::sin(kTwoPi * (f0 * 2.752f) * t) * e3 +
                     0.18f * std::sin(kTwoPi * (f0 * 0.5f) * t) * eSub;
            },
            0.006f, 0.050f);
        registerProc("chime", std::move(samples), frames);
    }

    m_proceduralBuilt = true;
}

std::shared_ptr<AudioSystem::ClipBuffer> AudioSystem::LoadWavClip(const std::string& filePath, float& outDurationSec) {
    outDurationSec = 0.0f;

    SDL_AudioSpec wavSpec{};
    Uint8* wavBuf = nullptr;
    Uint32 wavLen = 0;
    if (!SDL_LoadWAV(filePath.c_str(), &wavSpec, &wavBuf, &wavLen)) {
        Logger::Warn("AudioSystem: failed to load WAV '" + filePath + "': " + SDL_GetError());
        return nullptr;
    }

    auto cleanup = [&]() {
        if (wavBuf) {
            SDL_FreeWAV(wavBuf);
            wavBuf = nullptr;
        }
    };

    if (wavLen == 0 || wavLen > static_cast<Uint32>(std::numeric_limits<int>::max() / 4)) {
        Logger::Warn("AudioSystem: invalid or oversized WAV '" + filePath + "'");
        cleanup();
        return nullptr;
    }

    SDL_AudioCVT cvt{};
    const int buildRc = SDL_BuildAudioCVT(
        &cvt,
        wavSpec.format, wavSpec.channels, wavSpec.freq,
        AUDIO_F32SYS, kChannels, kSampleRate);

    if (buildRc < 0) {
        Logger::Warn("AudioSystem: cannot convert WAV '" + filePath + "': " + SDL_GetError());
        cleanup();
        return nullptr;
    }

    auto clip = std::make_shared<ClipBuffer>();

    if (buildRc == 0) {
        // Already F32SYS stereo 44100 Hz.
        const std::size_t totalFloats = static_cast<std::size_t>(wavLen) / sizeof(float);
        const std::size_t frameCount = totalFloats / static_cast<std::size_t>(kChannels);
        if (frameCount == 0) {
            cleanup();
            return nullptr;
        }
        clip->frameCount = frameCount;
        clip->samples.resize(frameCount * static_cast<std::size_t>(kChannels));
        std::memcpy(clip->samples.data(), wavBuf, clip->samples.size() * sizeof(float));
    } else {
        cvt.len = static_cast<int>(wavLen);
        const std::size_t allocBytes =
            static_cast<std::size_t>(cvt.len) * static_cast<std::size_t>(std::max(1, cvt.len_mult));
        std::vector<Uint8> convBuf(allocBytes, 0);
        std::memcpy(convBuf.data(), wavBuf, wavLen);
        cvt.buf = convBuf.data();

        if (SDL_ConvertAudio(&cvt) < 0) {
            Logger::Warn("AudioSystem: SDL_ConvertAudio failed for '" + filePath + "': " + SDL_GetError());
            cleanup();
            return nullptr;
        }

        const std::size_t outBytes = (cvt.len_cvt > 0) ? static_cast<std::size_t>(cvt.len_cvt) : 0u;
        const std::size_t totalFloats = outBytes / sizeof(float);
        const std::size_t frameCount = totalFloats / static_cast<std::size_t>(kChannels);
        if (frameCount == 0) {
            cleanup();
            return nullptr;
        }

        clip->frameCount = frameCount;
        clip->samples.resize(frameCount * static_cast<std::size_t>(kChannels));
        std::memcpy(clip->samples.data(), convBuf.data(), clip->samples.size() * sizeof(float));
    }

    cleanup();
    outDurationSec = static_cast<float>(clip->frameCount) / static_cast<float>(kSampleRate);
    return clip;
}

void AudioSystem::RefreshClips(const std::string& dir) {
    EnsureProceduralClips();

    // Build updated clip tables off-lock so disk I/O never stalls the audio thread.
    std::unordered_map<std::string, std::shared_ptr<const ClipBuffer>> newClips;
    std::map<std::string, AudioClipInfo> newInfos;

    for (const auto& [name, entry] : m_proceduralClips) {
        newClips[name] = entry.buffer;
        newInfos[name] = entry.info;
    }

    int externalLoaded = 0;
    std::error_code ec;
    if (!dir.empty() && fs::exists(dir, ec) && fs::is_directory(dir, ec)) {
        const fs::path baseDir(dir);
        for (const auto& entry : fs::recursive_directory_iterator(baseDir, ec)) {
            if (ec) {
                break;
            }
            if (!entry.is_regular_file(ec)) {
                continue;
            }
            const fs::path p = entry.path();
            if (ToLowerCopy(p.extension().string()) != ".wav") {
                continue;
            }

            float durationSec = 0.0f;
            auto clipBuf = LoadWavClip(p.string(), durationSec);
            if (!clipBuf) {
                continue;
            }

            fs::path rel = fs::relative(p, baseDir, ec);
            std::string clipName;
            if (!ec && !rel.empty()) {
                rel.replace_extension();
                clipName = rel.generic_string();
            } else {
                clipName = p.stem().string();
            }
            if (clipName.empty()) {
                continue;
            }

            AudioClipInfo info;
            info.name = clipName;
            info.durationSec = durationSec;
            info.procedural = false;
            info.path = p.generic_string();

            newClips[clipName] = std::move(clipBuf);
            newInfos[clipName] = std::move(info);
            ++externalLoaded;
        }
    }

    std::vector<std::string> newList;
    newList.reserve(newInfos.size());
    for (const auto& [name, _] : newInfos) {
        newList.push_back(name);
    }

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_clips = std::move(newClips);
        m_clipInfos = std::move(newInfos);
        m_clipList = std::move(newList);
    }

    if (externalLoaded > 0) {
        Logger::Info("AudioSystem: loaded " + std::to_string(externalLoaded) +
                     " external WAV clip(s) from '" + dir + "'");
    }
}

int AudioSystem::PlayClip(const std::string& clipName, float volume, float pitch, bool loop, float pan) {
    if (clipName.empty()) {
        return -1;
    }

    const float safeVolume = std::isfinite(volume) ? std::clamp(volume, 0.0f, 4.0f) : 1.0f;
    const float safePitch = std::isfinite(pitch) ? std::clamp(pitch, 0.1f, 4.0f) : 1.0f;
    const float safePan = std::isfinite(pan) ? std::clamp(pan, -1.0f, 1.0f) : 0.0f;

    std::lock_guard<std::mutex> lock(m_mutex);

    const auto it = m_clips.find(clipName);
    if (it == m_clips.end() || !it->second || it->second->frameCount == 0) {
        return -1;
    }

    // Prefer an inactive slot; otherwise steal the oldest non-looping voice (or oldest overall).
    std::size_t chosenSlot = kMaxVoices;
    for (std::size_t i = 0; i < m_voices.size(); ++i) {
        if (!m_voices[i].active) {
            chosenSlot = i;
            break;
        }
    }

    if (chosenSlot == kMaxVoices) {
        std::size_t oldestNonLoop = kMaxVoices;
        std::uint64_t oldestNonLoopOrder = std::numeric_limits<std::uint64_t>::max();
        std::size_t oldestAny = 0;
        std::uint64_t oldestAnyOrder = std::numeric_limits<std::uint64_t>::max();

        for (std::size_t i = 0; i < m_voices.size(); ++i) {
            if (m_voices[i].startOrder < oldestAnyOrder) {
                oldestAnyOrder = m_voices[i].startOrder;
                oldestAny = i;
            }
            if (!m_voices[i].loop && m_voices[i].startOrder < oldestNonLoopOrder) {
                oldestNonLoopOrder = m_voices[i].startOrder;
                oldestNonLoop = i;
            }
        }
        chosenSlot = (oldestNonLoop < kMaxVoices) ? oldestNonLoop : oldestAny;
    }

    int voiceId = m_nextVoiceId++;
    if (m_nextVoiceId <= 0) {
        m_nextVoiceId = 1;
    }

    Voice& v = m_voices[chosenSlot];
    v.id = voiceId;
    v.startOrder = ++m_voiceCounter;
    v.buffer = it->second;
    v.framePos = 0.0;
    v.volume = safeVolume;
    v.pitch = safePitch;
    v.pan = safePan;
    v.loop = loop;
    v.active = true;

    return voiceId;
}

void AudioSystem::StopVoice(int voiceId) {
    if (voiceId <= 0) {
        return;
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    for (auto& v : m_voices) {
        if (v.active && v.id == voiceId) {
            v = Voice{};
            break;
        }
    }
}

void AudioSystem::StopAll() {
    std::lock_guard<std::mutex> lock(m_mutex);
    for (auto& v : m_voices) {
        v = Voice{};
    }
}

void AudioSystem::SetMasterVolume(float v) {
    if (!std::isfinite(v)) {
        return;
    }
    std::lock_guard<std::mutex> lock(m_mutex);
    m_masterVolume = std::clamp(v, 0.0f, 1.0f);
}

float AudioSystem::GetMasterVolume() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_masterVolume;
}

void AudioSystem::SetMuted(bool m) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_muted = m;
}

bool AudioSystem::IsMuted() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_muted;
}

const std::vector<std::string>& AudioSystem::GetClipList() const {
    return m_clipList;
}

const std::map<std::string, AudioClipInfo>& AudioSystem::GetClipInfos() const {
    return m_clipInfos;
}

AudioStats AudioSystem::GetStats() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    int activeCount = 0;
    for (const auto& v : m_voices) {
        if (v.active) {
            ++activeCount;
        }
    }

    AudioStats stats;
    stats.deviceOpen = m_deviceOpen;
    stats.activeVoices = activeCount;
    stats.loadedClips = static_cast<int>(m_clips.size());
    stats.masterVolume = m_masterVolume;
    stats.muted = m_muted;
    return stats;
}

void SDLCALL AudioSystem::AudioCallback(void* userdata, Uint8* stream, int len) {
    if (!stream || len <= 0) {
        return;
    }
    std::memset(stream, 0, static_cast<std::size_t>(len));

    auto* self = static_cast<AudioSystem*>(userdata);
    if (!self) {
        return;
    }

    const int frameCount = len / static_cast<int>(sizeof(float) * kChannels);
    if (frameCount <= 0) {
        return;
    }

    self->MixAudio(reinterpret_cast<float*>(stream), frameCount);
}

void AudioSystem::MixAudio(float* out, int frameCount) {
    std::lock_guard<std::mutex> lock(m_mutex);

    const bool outputActive = (!m_muted && m_masterVolume > 0.0f);
    const float masterVol = outputActive ? m_masterVolume : 0.0f;

    for (auto& voice : m_voices) {
        if (!voice.active) {
            continue;
        }
        if (!voice.buffer || voice.buffer->frameCount == 0) {
            voice = Voice{};
            continue;
        }

        const float* src = voice.buffer->samples.data();
        const std::size_t numFrames = voice.buffer->frameCount;
        const double numFramesD = static_cast<double>(numFrames);
        const double step = static_cast<double>(voice.pitch);

        // Constant-power stereo pan law: pan in [-1, 1] -> angle in [0, pi/2].
        const float angle = (voice.pan + 1.0f) * (kPi * 0.25f);
        const float gainL = voice.volume * std::cos(angle);
        const float gainR = voice.volume * std::sin(angle);

        for (int f = 0; f < frameCount; ++f) {
            if (voice.framePos >= numFramesD) {
                if (voice.loop) {
                    voice.framePos = std::fmod(voice.framePos, numFramesD);
                } else {
                    voice = Voice{};
                    break;
                }
            }

            if (outputActive) {
                const std::size_t idx0 = static_cast<std::size_t>(voice.framePos);
                const float frac = static_cast<float>(voice.framePos - static_cast<double>(idx0));
                std::size_t idx1 = idx0 + 1;
                if (idx1 >= numFrames) {
                    idx1 = voice.loop ? 0u : idx0;
                }

                const float sL = src[idx0 * 2] * (1.0f - frac) + src[idx1 * 2] * frac;
                const float sR = src[idx0 * 2 + 1] * (1.0f - frac) + src[idx1 * 2 + 1] * frac;

                out[f * 2] += sL * gainL;
                out[f * 2 + 1] += sR * gainR;
            }

            voice.framePos += step;
        }

        if (voice.active && voice.framePos >= numFramesD) {
            if (voice.loop) {
                voice.framePos = std::fmod(voice.framePos, numFramesD);
            } else {
                voice = Voice{};
            }
        }
    }

    if (outputActive) {
        const int totalSamples = frameCount * kChannels;
        for (int i = 0; i < totalSamples; ++i) {
            out[i] = SoftClip(out[i] * masterVol);
        }
    }
}
