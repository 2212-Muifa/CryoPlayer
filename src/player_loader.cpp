#include "player.h"

#include <windows.h>

#include <algorithm>
#include <cwchar>
#include <filesystem>
#include <iterator>
#include <string>

namespace cryo {

struct AudioPlayer::Impl {
    using CreateFn = void* (*)();
    using DestroyFn = void (*)(void*);
    using OpenFn = int (*)(void*, const wchar_t*, double, int);
    using ToggleFn = void (*)(void*);
    using StopFn = void (*)(void*);
    using SeekFn = void (*)(void*, double);
    using SystemListenFn = void (*)(void*, int);
    using IsSystemListenFn = int (*)(void*);
    using VolumeFn = void (*)(void*, float);
    using SnapshotFn = void (*)(void*, PlaybackSnapshot*);
    using VisualizationFn = void (*)(void*, VisualizationFrame*);
    using TextFn = size_t (*)(void*, wchar_t*, size_t);
    using CoverFn = size_t (*)(void*, std::uint8_t*, size_t);

    HMODULE module = nullptr;
    void* engine = nullptr;
    CreateFn create = nullptr;
    DestroyFn destroy = nullptr;
    OpenFn open = nullptr;
    ToggleFn toggle = nullptr;
    StopFn stop = nullptr;
    SeekFn seek = nullptr;
    SystemListenFn setSystemListen = nullptr;
    IsSystemListenFn isSystemListen = nullptr;
    VolumeFn setVolume = nullptr;
    SnapshotFn snapshot = nullptr;
    VisualizationFn visualization = nullptr;
    TextFn title = nullptr;
    TextFn artist = nullptr;
    TextFn album = nullptr;
    CoverFn cover = nullptr;
    std::wstring path;
    float volume = 0.72f;

    ~Impl() {
        if (engine != nullptr && destroy != nullptr) {
            destroy(engine);
            engine = nullptr;
        }
        if (module != nullptr) {
            FreeLibrary(module);
        }
    }

    template <typename Function>
    static Function Resolve(HMODULE library, const char* name) {
        return reinterpret_cast<Function>(
            GetProcAddress(library, name));
    }

    bool EnsureLoaded() {
        if (engine != nullptr) {
            return true;
        }

        wchar_t modulePath[32768]{};
        const DWORD length = GetModuleFileNameW(
            nullptr, modulePath, static_cast<DWORD>(std::size(modulePath)));
        if (length == 0 || length >= std::size(modulePath)) {
            return false;
        }
        std::filesystem::path libraryPath =
            std::filesystem::path(modulePath).parent_path() / L"CryoEngine.dll";
        module = LoadLibraryExW(
            libraryPath.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (module == nullptr) {
            return false;
        }

        create = Resolve<CreateFn>(module, "CryoEngineCreate");
        destroy = Resolve<DestroyFn>(module, "CryoEngineDestroy");
        open = Resolve<OpenFn>(module, "CryoEngineOpen");
        toggle = Resolve<ToggleFn>(module, "CryoEngineTogglePlayPause");
        stop = Resolve<StopFn>(module, "CryoEngineStop");
        seek = Resolve<SeekFn>(module, "CryoEngineSeek");
        setSystemListen =
            Resolve<SystemListenFn>(module, "CryoEngineSetSystemListen");
        isSystemListen =
            Resolve<IsSystemListenFn>(module, "CryoEngineIsSystemListen");
        setVolume = Resolve<VolumeFn>(module, "CryoEngineSetVolume");
        snapshot = Resolve<SnapshotFn>(module, "CryoEngineSnapshot");
        visualization =
            Resolve<VisualizationFn>(module, "CryoEngineVisualization");
        title = Resolve<TextFn>(module, "CryoEngineTitle");
        artist = Resolve<TextFn>(module, "CryoEngineArtist");
        album = Resolve<TextFn>(module, "CryoEngineAlbum");
        cover = Resolve<CoverFn>(module, "CryoEngineCover");
        if (create == nullptr || destroy == nullptr || open == nullptr ||
            toggle == nullptr || stop == nullptr || seek == nullptr ||
            setSystemListen == nullptr || isSystemListen == nullptr ||
            setVolume == nullptr || snapshot == nullptr ||
            visualization == nullptr || title == nullptr ||
            artist == nullptr || album == nullptr || cover == nullptr) {
            FreeLibrary(module);
            module = nullptr;
            return false;
        }

        engine = create();
        if (engine == nullptr) {
            FreeLibrary(module);
            module = nullptr;
            return false;
        }
        setVolume(engine, volume);
        return true;
    }

    std::wstring FetchText(TextFn getter) const {
        if (engine == nullptr || getter == nullptr) {
            return {};
        }
        const size_t required = getter(engine, nullptr, 0);
        if (required <= 1) {
            return {};
        }
        std::wstring value(required, L'\0');
        getter(engine, value.data(), value.size());
        value.resize(std::wcslen(value.c_str()));
        return value;
    }
};

AudioPlayer::AudioPlayer() : impl_(std::make_unique<Impl>()) {}

AudioPlayer::~AudioPlayer() = default;

bool AudioPlayer::OpenFile(
    const std::wstring& path, double startSeconds, bool play) {
    if (path.empty() || !impl_->EnsureLoaded()) {
        return false;
    }
    if (impl_->open(
            impl_->engine, path.c_str(), startSeconds, play ? 1 : 0) == 0) {
        return false;
    }
    impl_->path = path;
    return true;
}

void AudioPlayer::TogglePlayPause() {
    if (impl_->engine != nullptr) {
        impl_->toggle(impl_->engine);
    }
}

void AudioPlayer::Stop() {
    if (impl_->engine != nullptr) {
        impl_->stop(impl_->engine);
    }
}

void AudioPlayer::Seek(double seconds) {
    if (impl_->engine != nullptr) {
        impl_->seek(impl_->engine, seconds);
    }
}

void AudioPlayer::SetSystemListen(bool enabled) {
    if (!impl_->EnsureLoaded()) {
        return;
    }
    impl_->setSystemListen(impl_->engine, enabled ? 1 : 0);
}

bool AudioPlayer::SystemListening() const {
    return impl_->engine != nullptr &&
           impl_->isSystemListen(impl_->engine) != 0;
}

void AudioPlayer::SetVolume(float volume) {
    impl_->volume = std::clamp(volume, 0.0f, 1.0f);
    if (impl_->engine != nullptr) {
        impl_->setVolume(impl_->engine, impl_->volume);
    }
}

float AudioPlayer::Volume() const {
    return impl_->volume;
}

PlaybackSnapshot AudioPlayer::Snapshot() const {
    PlaybackSnapshot result;
    if (impl_->engine != nullptr) {
        impl_->snapshot(impl_->engine, &result);
    }
    return result;
}

VisualizationFrame AudioPlayer::Visualization() const {
    VisualizationFrame result;
    if (impl_->engine != nullptr) {
        impl_->visualization(impl_->engine, &result);
    }
    return result;
}

TrackInfo AudioPlayer::Metadata() const {
    TrackInfo result;
    if (impl_->engine == nullptr) {
        return result;
    }
    result.title = impl_->FetchText(impl_->title);
    result.artist = impl_->FetchText(impl_->artist);
    result.album = impl_->FetchText(impl_->album);
    if (impl_->cover == nullptr) {
        return result;
    }
    const size_t size = impl_->cover(impl_->engine, nullptr, 0);
    if (size > 0) {
        result.cover.resize(size);
        impl_->cover(impl_->engine, result.cover.data(), result.cover.size());
    }
    return result;
}

const std::wstring& AudioPlayer::CurrentPath() const {
    return impl_->path;
}

bool AudioPlayer::HasFile() const {
    return !impl_->path.empty();
}

}  // namespace cryo
