#ifndef AUDIO_SYSTEM_H
#define AUDIO_SYSTEM_H

#if defined(_WIN32) && !defined(_WIN32_WINNT)
#define _WIN32_WINNT 0x0601
#endif
#include <SDL.h>

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

struct AudioClipInfo {
    std::string name;
    float durationSec = 0.0f;
    bool procedural = true;
    std::string path;
};

struct AudioStats {
    bool deviceOpen = false;
    int activeVoices = 0;
    int loadedClips = 0;
    float masterVolume = 0.8f;
    bool muted = false;
};

class AudioSystem {
public:
    static constexpr int kSampleRate = 44100;
    static constexpr int kChannels = 2;
    static constexpr int kBufferSamples = 1024;
    static constexpr int kMaxVoices = 32;

    AudioSystem();
    ~AudioSystem();

    AudioSystem(const AudioSystem&) = delete;
    AudioSystem& operator=(const AudioSystem&) = delete;
    AudioSystem(AudioSystem&&) = delete;
    AudioSystem& operator=(AudioSystem&&) = delete;

    // Initializes procedural synth clips, scans external WAVs, and opens the SDL2 F32 stereo
    // audio device. Returns true when hardware audio output is open; if unavailable (e.g. headless
    // environment), degrades gracefully to silent fallback mode while keeping clip registry and
    // logical voice state operational.
    bool Init();
    void Shutdown();

    void RefreshClips(const std::string& dir = "assets/audio");

    int PlayClip(const std::string& clipName,
                 float volume = 1.0f,
                 float pitch = 1.0f,
                 bool loop = false,
                 float pan = 0.0f);
    void StopVoice(int voiceId);
    void StopAll();

    void SetMasterVolume(float v);
    float GetMasterVolume() const;

    void SetMuted(bool m);
    bool IsMuted() const;

    const std::vector<std::string>& GetClipList() const;
    const std::map<std::string, AudioClipInfo>& GetClipInfos() const;
    AudioStats GetStats() const;

private:
    struct ClipBuffer {
        // Interleaved stereo float32 samples at kSampleRate (length = frameCount * 2).
        std::vector<float> samples;
        std::size_t frameCount = 0;
    };

    struct ClipEntry {
        std::shared_ptr<const ClipBuffer> buffer;
        AudioClipInfo info;
    };

    struct Voice {
        int id = 0;
        std::uint64_t startOrder = 0;
        std::shared_ptr<const ClipBuffer> buffer;
        double framePos = 0.0;
        float volume = 1.0f;
        float pitch = 1.0f;
        float pan = 0.0f;
        bool loop = false;
        bool active = false;
    };

    static void SDLCALL AudioCallback(void* userdata, Uint8* stream, int len);
    void MixAudio(float* out, int frameCount);

    void EnsureProceduralClips();
    static std::shared_ptr<ClipBuffer> LoadWavClip(const std::string& filePath, float& outDurationSec);

    mutable std::mutex m_mutex;

    SDL_AudioDeviceID m_deviceId = 0;
    bool m_deviceOpen = false;
    bool m_initialized = false;
    bool m_initializedSdlAudio = false;
    bool m_proceduralBuilt = false;

    float m_masterVolume = 0.8f;
    bool m_muted = false;

    int m_nextVoiceId = 1;
    std::uint64_t m_voiceCounter = 0;
    std::array<Voice, kMaxVoices> m_voices{};

    std::unordered_map<std::string, ClipEntry> m_proceduralClips;
    std::unordered_map<std::string, std::shared_ptr<const ClipBuffer>> m_clips;
    std::map<std::string, AudioClipInfo> m_clipInfos;
    std::vector<std::string> m_clipList;
};

#endif
