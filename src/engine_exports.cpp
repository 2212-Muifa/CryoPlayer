#include "player.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cwchar>

#define CRYO_EXPORT extern "C" __declspec(dllexport)

CRYO_EXPORT void* CryoEngineCreate() {
    try {
        return new cryo::AudioPlayer();
    } catch (...) {
        return nullptr;
    }
}
CRYO_EXPORT void CryoEngineDestroy(void* engine) {
    delete static_cast<cryo::AudioPlayer*>(engine);
}

CRYO_EXPORT int CryoEngineOpen(
    void* engine,
    const wchar_t* path,
    double startSeconds,
    int play) {
    if (engine == nullptr || path == nullptr) {
        return 0;
    }
    return static_cast<cryo::AudioPlayer*>(engine)->OpenFile(
               path, startSeconds, play != 0)
               ? 1
               : 0;
}

CRYO_EXPORT void CryoEngineTogglePlayPause(void* engine) {
    if (engine != nullptr) {
        static_cast<cryo::AudioPlayer*>(engine)->TogglePlayPause();
    }
}

CRYO_EXPORT void CryoEngineStop(void* engine) {
    if (engine != nullptr) {
        static_cast<cryo::AudioPlayer*>(engine)->Stop();
    }
}

CRYO_EXPORT void CryoEngineSeek(void* engine, double seconds) {
    if (engine != nullptr) {
        static_cast<cryo::AudioPlayer*>(engine)->Seek(seconds);
    }
}

CRYO_EXPORT void CryoEngineSetSystemListen(void* engine, int enabled) {
    if (engine != nullptr) {
        static_cast<cryo::AudioPlayer*>(engine)->SetSystemListen(enabled != 0);
    }
}

CRYO_EXPORT int CryoEngineIsSystemListen(void* engine) {
    return engine != nullptr &&
                   static_cast<cryo::AudioPlayer*>(engine)->SystemListening()
               ? 1
               : 0;
}

CRYO_EXPORT void CryoEngineSetVolume(void* engine, float volume) {
    if (engine != nullptr) {
        static_cast<cryo::AudioPlayer*>(engine)->SetVolume(volume);
    }
}

CRYO_EXPORT void CryoEngineSnapshot(
    void* engine,
    cryo::PlaybackSnapshot* snapshot) {
    if (snapshot == nullptr) {
        return;
    }
    *snapshot = engine != nullptr
        ? static_cast<cryo::AudioPlayer*>(engine)->Snapshot()
        : cryo::PlaybackSnapshot{};
}

CRYO_EXPORT void CryoEngineVisualization(
    void* engine,
    cryo::VisualizationFrame* frame) {
    if (frame == nullptr) {
        return;
    }
    *frame = engine != nullptr
        ? static_cast<cryo::AudioPlayer*>(engine)->Visualization()
        : cryo::VisualizationFrame{};
}

namespace {

size_t CopyWideString(
    const std::wstring& source,
    wchar_t* destination,
    size_t capacity) {
    const size_t required = source.size() + 1;
    if (destination != nullptr && capacity > 0) {
        const size_t copied = std::min(source.size(), capacity - 1);
        std::wmemcpy(destination, source.data(), copied);
        destination[copied] = L'\0';
    }
    return required;
}

}  // namespace

CRYO_EXPORT size_t CryoEngineTitle(
    void* engine, wchar_t* destination, size_t capacity) {
    const std::wstring title = engine != nullptr
        ? static_cast<cryo::AudioPlayer*>(engine)->Title()
        : std::wstring{};
    return CopyWideString(title, destination, capacity);
}

CRYO_EXPORT size_t CryoEngineArtist(
    void* engine, wchar_t* destination, size_t capacity) {
    const std::wstring artist = engine != nullptr
        ? static_cast<cryo::AudioPlayer*>(engine)->Artist()
        : std::wstring{};
    return CopyWideString(artist, destination, capacity);
}

CRYO_EXPORT size_t CryoEngineAlbum(
    void* engine, wchar_t* destination, size_t capacity) {
    const std::wstring album = engine != nullptr
        ? static_cast<cryo::AudioPlayer*>(engine)->Album()
        : std::wstring{};
    return CopyWideString(album, destination, capacity);
}

CRYO_EXPORT size_t CryoEngineCover(
    void* engine, std::uint8_t* destination, size_t capacity) {
    return engine != nullptr
        ? static_cast<cryo::AudioPlayer*>(engine)->CopyCover(
              destination,
              capacity)
        : 0;
}
