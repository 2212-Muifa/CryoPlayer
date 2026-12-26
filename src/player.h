#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace cryo {

inline constexpr int kAnalysisBands = 64;
inline constexpr int kWaveformPoints = 160;
inline constexpr int kAnalysisRate = 48000;

enum class PlaybackState : int {
    Idle,
    Loading,
    Playing,
    Paused,
    Ended,
    Error,
};

struct PlaybackSnapshot {
    PlaybackState state = PlaybackState::Idle;
    double positionSeconds = 0.0;
    double durationSeconds = 0.0;
    bool hasFile = false;
    bool systemListening = false;
};

struct TrackInfo {
    std::wstring title;
    std::wstring artist;
    std::wstring album;
    std::vector<std::uint8_t> cover;
};

struct VisualizationFrame {
    std::array<float, kAnalysisBands> bands{};
    std::array<float, kAnalysisBands> energyBands{};
    std::array<float, kWaveformPoints> waveform{};
};

class AudioPlayer {
public:
    AudioPlayer();
    ~AudioPlayer();

    AudioPlayer(const AudioPlayer&) = delete;
    AudioPlayer& operator=(const AudioPlayer&) = delete;

    bool OpenFile(const std::wstring& path, double startSeconds = 0.0, bool play = true);
    void TogglePlayPause();
    void Stop();
    void Seek(double seconds);
    void SetSystemListen(bool enabled);
    bool SystemListening() const;

    void SetVolume(float volume);
    float Volume() const;

    PlaybackSnapshot Snapshot() const;
    VisualizationFrame Visualization() const;
    TrackInfo Metadata() const;

#ifdef CRYO_ENGINE_BUILD
    std::wstring Title() const;
    std::wstring Artist() const;
    std::wstring Album() const;
    size_t CopyCover(std::uint8_t* destination, size_t capacity) const;
#endif

    const std::wstring& CurrentPath() const;
    bool HasFile() const;

private:
#ifdef CRYO_ENGINE_BUILD
    class Session;
    class LoopbackSession;

    std::wstring path_;
    mutable std::unique_ptr<Session> session_;
    mutable std::unique_ptr<LoopbackSession> loopback_;
    bool systemListening_ = false;
    double resumePosition_ = 0.0;
    float volume_ = 0.72f;
#else
    struct Impl;
    std::unique_ptr<Impl> impl_;
#endif
};

}  // namespace cryo
