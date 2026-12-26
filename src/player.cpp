#include "player.h"

#include <initguid.h>
#include <audioclient.h>
#include <ksmedia.h>
#include <mmdeviceapi.h>
#include <windows.h>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
#include <libavutil/mathematics.h>
#include <libavutil/opt.h>
#include <libavutil/samplefmt.h>
#include <libswresample/swresample.h>
}

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <complex>
#include <condition_variable>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <numbers>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace cryo {
namespace {

constexpr int kFftSize = 2048;
constexpr int kOutputChannels = 2;
constexpr int kOutputRate = kAnalysisRate;
constexpr size_t kDecodeRingFrames = 32768;
constexpr size_t kHistoryFrames = kAnalysisRate * 4;

std::string WideToUtf8(const std::wstring& text) {
    if (text.empty()) {
        return {};
    }

    const int size = WideCharToMultiByte(
        CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    if (size <= 0) {
        return {};
    }

    std::string result(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(
        CP_UTF8,
        0,
        text.data(),
        static_cast<int>(text.size()),
        result.data(),
        size,
        nullptr,
        nullptr);
    return result;
}

std::wstring Utf8ToWide(const char* text) {
    if (text == nullptr || *text == '\0') {
        return {};
    }
    const int textSize = static_cast<int>(std::strlen(text));
    const int size = MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, text, textSize, nullptr, 0);
    if (size <= 0) {
        return {};
    }
    std::wstring result(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, text, textSize, result.data(), size);
    return result;
}

std::wstring ReadMetadataValue(
    const AVFormatContext* format,
    const AVStream* stream,
    const char* key) {
    const AVDictionaryEntry* entry = av_dict_get(
        format != nullptr ? format->metadata : nullptr,
        key,
        nullptr,
        0);
    if (entry == nullptr && stream != nullptr) {
        entry = av_dict_get(stream->metadata, key, nullptr, 0);
    }
    if (entry == nullptr) {
        std::string upperKey(key);
        for (char& character : upperKey) {
            character = static_cast<char>(
                std::toupper(static_cast<unsigned char>(character)));
        }
        if (format != nullptr) {
            entry = av_dict_get(
                format->metadata, upperKey.c_str(), nullptr, 0);
        }
        if (entry == nullptr && stream != nullptr) {
            entry = av_dict_get(
                stream->metadata, upperKey.c_str(), nullptr, 0);
        }
    }
    return entry != nullptr ? Utf8ToWide(entry->value) : std::wstring{};
}

std::string AvErrorText(int error) {
    char buffer[AV_ERROR_MAX_STRING_SIZE]{};
    av_strerror(error, buffer, sizeof(buffer));
    return buffer;
}

void TraceLine(const std::string& text) {
    wchar_t path[32768]{};
    const DWORD length = GetEnvironmentVariableW(
        L"CRYO_LOG", path, static_cast<DWORD>(std::size(path)));
    if (length == 0 || length >= std::size(path)) {
        return;
    }
    HANDLE file = CreateFileW(
        path,
        FILE_APPEND_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return;
    }
    const std::string line = text + "\n";
    DWORD written = 0;
    WriteFile(
        file,
        line.data(),
        static_cast<DWORD>(line.size()),
        &written,
        nullptr);
    CloseHandle(file);
}

void ReleaseCom(IUnknown* object) {
    if (object != nullptr) {
        object->Release();
    }
}

class FloatRing {
public:
    explicit FloatRing(size_t capacityFrames)
        : capacity_(capacityFrames), samples_(capacityFrames * kOutputChannels) {}

    bool Write(const float* source, size_t frames) {
        size_t remaining = frames;
        const float* input = source;

        while (remaining > 0) {
            std::unique_lock lock(mutex_);
            spaceAvailable_.wait(lock, [&] {
                return cancelled_ || count_ < capacity_;
            });
            if (cancelled_) {
                return false;
            }

            const size_t freeFrames = capacity_ - count_;
            const size_t chunk = std::min(remaining, freeFrames);
            const size_t writePosition = writeFrame_;
            const size_t first = std::min(chunk, capacity_ - writePosition);
            std::memcpy(
                &samples_[writePosition * kOutputChannels],
                input,
                first * kOutputChannels * sizeof(float));
            if (chunk > first) {
                std::memcpy(
                    &samples_[0],
                    input + first * kOutputChannels,
                    (chunk - first) * kOutputChannels * sizeof(float));
            }

            count_ += chunk;
            writeFrame_ = (writeFrame_ + chunk) % capacity_;
            input += chunk * kOutputChannels;
            remaining -= chunk;
            lock.unlock();
            frameAvailable_.notify_all();
        }
        return true;
    }

    size_t Read(float* destination, size_t maxFrames) {
        std::lock_guard lock(mutex_);
        const size_t frames = std::min(maxFrames, count_);
        if (frames == 0) {
            return 0;
        }

        const size_t first = std::min(frames, capacity_ - readFrame_);
        std::memcpy(
            destination,
            &samples_[readFrame_ * kOutputChannels],
            first * kOutputChannels * sizeof(float));
        if (frames > first) {
            std::memcpy(
                destination + first * kOutputChannels,
                &samples_[0],
                (frames - first) * kOutputChannels * sizeof(float));
        }

        readFrame_ = (readFrame_ + frames) % capacity_;
        count_ -= frames;
        spaceAvailable_.notify_all();
        return frames;
    }

    void WaitForFrames(size_t wanted, const std::atomic<bool>& stop) {
        std::unique_lock lock(mutex_);
        frameAvailable_.wait_for(lock, std::chrono::milliseconds(50), [&] {
            return stop.load() || cancelled_ || writerClosed_ || count_ >= wanted;
        });
    }

    bool IsClosed() const {
        std::lock_guard lock(mutex_);
        return writerClosed_;
    }

    size_t AvailableFrames() const {
        std::lock_guard lock(mutex_);
        return count_;
    }

    void CloseWriter() {
        {
            std::lock_guard lock(mutex_);
            writerClosed_ = true;
        }
        spaceAvailable_.notify_all();
        frameAvailable_.notify_all();
    }

    void Cancel() {
        {
            std::lock_guard lock(mutex_);
            cancelled_ = true;
            writerClosed_ = true;
        }
        spaceAvailable_.notify_all();
        frameAvailable_.notify_all();
    }

private:
    size_t capacity_ = 0;
    std::vector<float> samples_;
    mutable std::mutex mutex_;
    std::condition_variable spaceAvailable_;
    std::condition_variable frameAvailable_;
    size_t readFrame_ = 0;
    size_t writeFrame_ = 0;
    size_t count_ = 0;
    bool cancelled_ = false;
    bool writerClosed_ = false;
};

class AnalysisHistory {
public:
    AnalysisHistory() : samples_(kHistoryFrames * kOutputChannels, 0.0f) {}

    void Write(uint64_t startFrame, const float* source, size_t frames) {
        std::lock_guard lock(mutex_);
        for (size_t index = 0; index < frames; ++index) {
            const uint64_t absoluteFrame = startFrame + index;
            const size_t position = static_cast<size_t>(absoluteFrame % kHistoryFrames);
            samples_[position * kOutputChannels] = source[index * kOutputChannels];
            samples_[position * kOutputChannels + 1] =
                source[index * kOutputChannels + 1];
        }
        highestFrame_ = std::max(highestFrame_, startFrame + frames);
    }

    void ReadStereo(
        uint64_t endFrame,
        float* leftDestination,
        float* rightDestination,
        size_t frames) const {
        std::lock_guard lock(mutex_);
        const uint64_t startFrame = endFrame > frames ? endFrame - frames : 0;
        const uint64_t missingPrefix = endFrame > frames ? 0 : frames - endFrame;

        std::fill(leftDestination, leftDestination + missingPrefix, 0.0f);
        std::fill(rightDestination, rightDestination + missingPrefix, 0.0f);
        for (size_t index = static_cast<size_t>(missingPrefix); index < frames; ++index) {
            const uint64_t absoluteFrame = startFrame + index;
            if (absoluteFrame >= highestFrame_ ||
                absoluteFrame + kHistoryFrames < highestFrame_) {
                leftDestination[index] = 0.0f;
                rightDestination[index] = 0.0f;
                continue;
            }

            const size_t position = static_cast<size_t>(absoluteFrame % kHistoryFrames);
            leftDestination[index] = samples_[position * kOutputChannels];
            rightDestination[index] = samples_[position * kOutputChannels + 1];
        }
    }

private:
    mutable std::mutex mutex_;
    std::vector<float> samples_;
    uint64_t highestFrame_ = 0;
};

void Fft(std::vector<std::complex<float>>& data) {
    const size_t count = data.size();
    for (size_t index = 1, reversed = 0; index < count; ++index) {
        size_t bit = count >> 1;
        for (; (reversed & bit) != 0; bit >>= 1) {
            reversed ^= bit;
        }
        reversed ^= bit;
        if (index < reversed) {
            std::swap(data[index], data[reversed]);
        }
    }

    for (size_t length = 2; length <= count; length <<= 1) {
        const float angle =
            -2.0f * std::numbers::pi_v<float> / static_cast<float>(length);
        const std::complex<float> step(std::cos(angle), std::sin(angle));
        for (size_t start = 0; start < count; start += length) {
            std::complex<float> multiplier(1.0f, 0.0f);
            for (size_t offset = 0; offset < length / 2; ++offset) {
                const auto even = data[start + offset];
                const auto odd = data[start + offset + length / 2] * multiplier;
                data[start + offset] = even + odd;
                data[start + offset + length / 2] = even - odd;
                multiplier *= step;
            }
        }
    }
}

VisualizationFrame AnalyzeHistory(
    const AnalysisHistory& history,
    uint64_t endFrame) {
    VisualizationFrame result;
    std::vector<float> left(kFftSize, 0.0f);
    std::vector<float> right(kFftSize, 0.0f);
    std::vector<float> waveSource(kFftSize, 0.0f);
    history.ReadStereo(endFrame, left.data(), right.data(), left.size());

    std::vector<std::complex<float>> leftFft(kFftSize);
    std::vector<std::complex<float>> rightFft(kFftSize);
    for (int index = 0; index < kFftSize; ++index) {
        const float window =
            0.5f -
            0.5f * std::cos(
                       2.0f * std::numbers::pi_v<float> *
                       static_cast<float>(index) /
                       static_cast<float>(kFftSize - 1));
        const size_t position = static_cast<size_t>(index);
        leftFft[position] =
            std::complex<float>(left[position] * window, 0.0f);
        rightFft[position] =
            std::complex<float>(right[position] * window, 0.0f);
        waveSource[position] =
            std::abs(left[position]) >= std::abs(right[position])
                ? left[position]
                : right[position];
    }
    Fft(leftFft);
    Fft(rightFft);

    constexpr float kMinFrequency = 32.0f;
    constexpr float kMaxFrequency = 18000.0f;
    const float binWidth = static_cast<float>(kOutputRate) / kFftSize;
    for (int band = 0; band < kAnalysisBands; ++band) {
        const float lowFrequency =
            kMinFrequency *
            std::pow(
                kMaxFrequency / kMinFrequency,
                static_cast<float>(band) / kAnalysisBands);
        const float highFrequency =
            kMinFrequency *
            std::pow(
                kMaxFrequency / kMinFrequency,
                static_cast<float>(band + 1) / kAnalysisBands);
        const int lowBin = std::clamp(
            static_cast<int>(std::floor(lowFrequency / binWidth)),
            1,
            kFftSize / 2 - 1);
        const int highBin = std::clamp(
            static_cast<int>(std::ceil(highFrequency / binWidth)),
            lowBin,
            kFftSize / 2 - 1);

        float power = 0.0f;
        for (int bin = lowBin; bin <= highBin; ++bin) {
            const size_t position = static_cast<size_t>(bin);
            power += 0.5f *
                     (std::norm(leftFft[position]) +
                      std::norm(rightFft[position]));
        }
        const float rawAmplitude =
            std::sqrt(power) / (kFftSize * 0.25f);
        result.energyBands[static_cast<size_t>(band)] = rawAmplitude;
        const float rawDecibels =
            20.0f * std::log10(std::max(rawAmplitude, 1.0e-6f));
        const float rawNormalized =
            std::clamp((rawDecibels + 80.0f) / 80.0f, 0.0f, 1.0f);
        result.bands[static_cast<size_t>(band)] =
            std::pow(rawNormalized, 0.45f);
    }

    for (int point = 0; point < kWaveformPoints; ++point) {
        const int first = point * kFftSize / kWaveformPoints;
        const int last =
            std::max(first + 1, (point + 1) * kFftSize / kWaveformPoints);
        float peak = 0.0f;
        for (int sample = first; sample < last; ++sample) {
            const float value = waveSource[static_cast<size_t>(sample)];
            if (std::abs(value) > std::abs(peak)) {
                peak = value;
            }
        }
        result.waveform[static_cast<size_t>(point)] =
            std::clamp(peak * 1.35f, -1.0f, 1.0f);
    }
    return result;
}

AVSampleFormat MixSampleFormat(const WAVEFORMATEX* format) {
    WORD tag = format->wFormatTag;
    const GUID* subformat = nullptr;
    if (tag == WAVE_FORMAT_EXTENSIBLE &&
        format->cbSize >= sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX)) {
        const auto* extensible = reinterpret_cast<const WAVEFORMATEXTENSIBLE*>(format);
        subformat = &extensible->SubFormat;
        if (IsEqualGUID(*subformat, KSDATAFORMAT_SUBTYPE_IEEE_FLOAT)) {
            tag = WAVE_FORMAT_IEEE_FLOAT;
        } else if (IsEqualGUID(*subformat, KSDATAFORMAT_SUBTYPE_PCM)) {
            tag = WAVE_FORMAT_PCM;
        }
    }

    if (tag == WAVE_FORMAT_IEEE_FLOAT && format->wBitsPerSample == 32) {
        return AV_SAMPLE_FMT_FLT;
    }
    if (tag == WAVE_FORMAT_PCM && format->wBitsPerSample == 16) {
        return AV_SAMPLE_FMT_S16;
    }
    if (tag == WAVE_FORMAT_PCM && format->wBitsPerSample == 32) {
        return AV_SAMPLE_FMT_S32;
    }
    return AV_SAMPLE_FMT_NONE;
}

}  // namespace

class AudioPlayer::Session {
public:
    explicit Session(float initialVolume) {
        targetVolume_.store(initialVolume);
        controlEvent_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    }

    ~Session() {
        StopWorkers();
        if (controlEvent_ != nullptr) {
            CloseHandle(controlEvent_);
        }
    }

    void Start(const std::wstring& path, double startSeconds, bool play) {
        baseSeconds_.store(std::max(0.0, startSeconds));
        paused_.store(!play);
        state_.store(static_cast<int>(
            play ? PlaybackState::Loading : PlaybackState::Paused));

        decoderThread_ = std::thread(&Session::DecodeMain, this, path, startSeconds);
        renderThread_ = std::thread(&Session::RenderMain, this);
    }

    void TogglePause() {
        const auto state = static_cast<PlaybackState>(state_.load());
        if (state == PlaybackState::Error || state == PlaybackState::Idle ||
            state == PlaybackState::Ended) {
            return;
        }
        paused_.store(!paused_.load());
        if (controlEvent_ != nullptr) {
            SetEvent(controlEvent_);
        }
    }

    void SetVolume(float volume) {
        targetVolume_.store(std::clamp(volume, 0.0f, 1.0f));
    }

    void SeekRelative(double seconds) {
        (void)seconds;
    }

    PlaybackSnapshot Snapshot() const {
        PlaybackSnapshot result;
        result.state = static_cast<PlaybackState>(state_.load());
        result.durationSeconds = durationSeconds_.load();
        result.hasFile = true;
        result.positionSeconds =
            baseSeconds_.load() +
            static_cast<double>(playedFrames_.load()) / kOutputRate;
        if (result.durationSeconds > 0.0) {
            result.positionSeconds =
                std::clamp(result.positionSeconds, 0.0, result.durationSeconds);
        }
        return result;
    }

    std::wstring Title() const {
        std::lock_guard lock(metadataMutex_);
        return metadata_.title;
    }

    std::wstring Artist() const {
        std::lock_guard lock(metadataMutex_);
        return metadata_.artist;
    }

    std::wstring Album() const {
        std::lock_guard lock(metadataMutex_);
        return metadata_.album;
    }

    size_t CopyCover(std::uint8_t* destination, size_t capacity) const {
        std::lock_guard lock(metadataMutex_);
        if (destination != nullptr && capacity > 0 && !metadata_.cover.empty()) {
            const size_t copied = std::min(capacity, metadata_.cover.size());
            std::memcpy(destination, metadata_.cover.data(), copied);
        }
        return metadata_.cover.size();
    }

    VisualizationFrame Visualization() const {
        if (state_.load() == static_cast<int>(PlaybackState::Loading)) {
            return {};
        }
        return AnalyzeHistory(history_, playedFrames_.load());
    }

    VisualizationFrame LegacyVisualization() const {
        VisualizationFrame result;
        if (state_.load() == static_cast<int>(PlaybackState::Loading)) {
            return result;
        }

        std::vector<float> left(kFftSize, 0.0f);
        std::vector<float> right(kFftSize, 0.0f);
        std::vector<float> waveSource(kFftSize, 0.0f);
        history_.ReadStereo(
            playedFrames_.load(), left.data(), right.data(), left.size());

        std::vector<std::complex<float>> leftFft(kFftSize);
        std::vector<std::complex<float>> rightFft(kFftSize);
        for (int index = 0; index < kFftSize; ++index) {
            const float window =
                0.5f -
                0.5f * std::cos(
                           2.0f * std::numbers::pi_v<float> *
                           static_cast<float>(index) /
                           static_cast<float>(kFftSize - 1));
            const size_t position = static_cast<size_t>(index);
            leftFft[position] =
                std::complex<float>(left[position] * window, 0.0f);
            rightFft[position] =
                std::complex<float>(right[position] * window, 0.0f);
            // No L+R averaging for the oscilloscope: keep whichever channel
            // carries the larger instantaneous excursion so side-only high
            // frequency content is never cancelled by phase cancellation.
            waveSource[position] =
                std::abs(left[position]) >= std::abs(right[position])
                    ? left[position]
                    : right[position];
        }
        Fft(leftFft);
        Fft(rightFft);

        constexpr float kMinFrequency = 32.0f;
        constexpr float kMaxFrequency = 18000.0f;
        const float binWidth = static_cast<float>(kOutputRate) / kFftSize;
        for (int band = 0; band < kAnalysisBands; ++band) {
            const float lowFrequency =
                kMinFrequency *
                std::pow(
                    kMaxFrequency / kMinFrequency,
                    static_cast<float>(band) / kAnalysisBands);
            const float highFrequency =
                kMinFrequency *
                std::pow(
                    kMaxFrequency / kMinFrequency,
                    static_cast<float>(band + 1) / kAnalysisBands);
            const int lowBin = std::clamp(
                static_cast<int>(std::floor(lowFrequency / binWidth)),
                1,
                kFftSize / 2 - 1);
            const int highBin = std::clamp(
                static_cast<int>(std::ceil(highFrequency / binWidth)),
                lowBin,
                kFftSize / 2 - 1);

            // Sum both channels independently in the power domain and sum all
            // bins in this logarithmic band. A single-bin maximum used to hide
            // wide stereo highs while favouring narrow bass peaks.
            float power = 0.0f;
            for (int bin = lowBin; bin <= highBin; ++bin) {
                const size_t position = static_cast<size_t>(bin);
                power += 0.5f *
                         (std::norm(leftFft[position]) +
                          std::norm(rightFft[position]));
            }

            const float rawAmplitude =
                std::sqrt(power) / (kFftSize * 0.25f);
            result.energyBands[static_cast<size_t>(band)] = rawAmplitude;

            // One unweighted spectrum drives the shadow, bars and node chain.
            const float rawDecibels =
                20.0f * std::log10(std::max(rawAmplitude, 1.0e-6f));
            const float rawNormalized =
                std::clamp((rawDecibels + 80.0f) / 80.0f, 0.0f, 1.0f);
            result.bands[static_cast<size_t>(band)] =
                std::pow(rawNormalized, 0.45f);
        }

        for (int point = 0; point < kWaveformPoints; ++point) {
            const int first =
                point * kFftSize / kWaveformPoints;
            const int last =
                std::max(first + 1, (point + 1) * kFftSize / kWaveformPoints);
            float peak = 0.0f;
            for (int sample = first; sample < last; ++sample) {
                const float value =
                    waveSource[static_cast<size_t>(sample)];
                if (std::abs(value) > std::abs(peak)) {
                    peak = value;
                }
            }
            result.waveform[static_cast<size_t>(point)] =
                std::clamp(peak * 1.35f, -1.0f, 1.0f);
        }
        return result;
    }

private:
    void SetMetadata(TrackInfo metadata) {
        std::lock_guard lock(metadataMutex_);
        metadata_ = std::move(metadata);
    }

    void SetState(PlaybackState state) {
        const int previous = state_.exchange(static_cast<int>(state));
        if (previous != static_cast<int>(state)) {
            TraceLine(
                "State " + std::to_string(previous) + " -> " +
                std::to_string(static_cast<int>(state)) +
                " played=" + std::to_string(playedFrames_.load()) +
                " duration=" + std::to_string(durationSeconds_.load()));
        }
    }

    void SetError(const char* where, int error) {
        if (stop_.load()) {
            return;
        }
        const std::string message =
            std::string("CryoPlayer: ") + where + ": " + AvErrorText(error) + "\n";
        OutputDebugStringA(message.c_str());
        TraceLine(message);
        SetState(PlaybackState::Error);
        ring_.Cancel();
        if (controlEvent_ != nullptr) {
            SetEvent(controlEvent_);
        }
    }

    void DecodeMain(std::wstring path, double startSeconds) {
        AVFormatContext* format = nullptr;
        AVCodecContext* decoder = nullptr;
        AVPacket* packet = nullptr;
        AVFrame* frame = nullptr;
        SwrContext* resampler = nullptr;
        AVChannelLayout inputLayout{};
        AVChannelLayout outputLayout{};

        const std::string utf8Path = WideToUtf8(path);
        const std::string prefixedPath =
            (path.size() >= 248 && path.rfind(L"\\\\?\\", 0) != 0)
                ? WideToUtf8(L"\\\\?\\" + path)
                : utf8Path;

        int result = avformat_open_input(
            &format, prefixedPath.c_str(), nullptr, nullptr);
        if (result < 0) {
            SetError("open", result);
            ring_.CloseWriter();
            return;
        }

        format->probesize = 512 * 1024;
        format->max_analyze_duration = AV_TIME_BASE;
        result = avformat_find_stream_info(format, nullptr);
        if (result < 0) {
            SetError("stream-info", result);
            avformat_close_input(&format);
            ring_.CloseWriter();
            return;
        }

        int streamIndex = av_find_best_stream(
            format, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
        if (streamIndex < 0) {
            SetError("audio-stream", streamIndex);
            avformat_close_input(&format);
            ring_.CloseWriter();
            return;
        }

        const AVStream* stream = format->streams[streamIndex];
        TrackInfo metadata;
        metadata.title = ReadMetadataValue(format, stream, "title");
        metadata.artist = ReadMetadataValue(format, stream, "artist");
        metadata.album = ReadMetadataValue(format, stream, "album");
        if (metadata.artist.empty()) {
            metadata.artist =
                ReadMetadataValue(format, stream, "album_artist");
        }
        for (unsigned index = 0; index < format->nb_streams; ++index) {
            const AVStream* picture = format->streams[index];
            if (picture == nullptr ||
                (picture->disposition & AV_DISPOSITION_ATTACHED_PIC) == 0 ||
                picture->attached_pic.data == nullptr ||
                picture->attached_pic.size <= 0 ||
                picture->attached_pic.size > 32 * 1024 * 1024) {
                continue;
            }
            metadata.cover.assign(
                picture->attached_pic.data,
                picture->attached_pic.data + picture->attached_pic.size);
            break;
        }
        SetMetadata(std::move(metadata));

        const AVCodec* codec = avcodec_find_decoder(stream->codecpar->codec_id);
        TraceLine(
            "Decoder stream=" + std::to_string(streamIndex) +
            " codec=" + std::to_string(static_cast<int>(stream->codecpar->codec_id)) +
            " rate=" + std::to_string(stream->codecpar->sample_rate) +
            " channels=" + std::to_string(stream->codecpar->ch_layout.nb_channels));
        if (codec == nullptr) {
            SetError("decoder", AVERROR_DECODER_NOT_FOUND);
            avformat_close_input(&format);
            ring_.CloseWriter();
            return;
        }

        decoder = avcodec_alloc_context3(codec);
        if (decoder == nullptr) {
            SetError("decoder-context", AVERROR(ENOMEM));
            avformat_close_input(&format);
            ring_.CloseWriter();
            return;
        }
        result = avcodec_parameters_to_context(decoder, stream->codecpar);
        if (result < 0) {
            SetError("codec-parameters", result);
        } else if (decoder->ch_layout.nb_channels <= 0) {
            av_channel_layout_default(&decoder->ch_layout, 2);
        }
        if (state_.load() != static_cast<int>(PlaybackState::Error)) {
            result = avcodec_open2(decoder, codec, nullptr);
            if (result < 0) {
                SetError("codec-open", result);
            }
        }

        double duration = 0.0;
        if (format->duration != AV_NOPTS_VALUE && format->duration > 0) {
            duration = static_cast<double>(format->duration) / AV_TIME_BASE;
        } else if (stream->duration != AV_NOPTS_VALUE && stream->duration > 0) {
            duration =
                static_cast<double>(stream->duration) * av_q2d(stream->time_base);
        }
        durationSeconds_.store(std::max(0.0, duration));

        if (state_.load() != static_cast<int>(PlaybackState::Error)) {
            av_channel_layout_default(&outputLayout, kOutputChannels);
            if (decoder->ch_layout.order == AV_CHANNEL_ORDER_UNSPEC ||
                decoder->ch_layout.nb_channels <= 0) {
                av_channel_layout_default(
                    &inputLayout, std::max(1, decoder->ch_layout.nb_channels));
            } else {
                av_channel_layout_copy(&inputLayout, &decoder->ch_layout);
            }

            result = swr_alloc_set_opts2(
                &resampler,
                &outputLayout,
                AV_SAMPLE_FMT_FLT,
                kOutputRate,
                &inputLayout,
                decoder->sample_fmt,
                decoder->sample_rate,
                0,
                nullptr);
            if (result < 0) {
                SetError("resampler-options", result);
            } else {
                result = swr_init(resampler);
                if (result < 0) {
                    SetError("resampler", result);
                }
            }
        }

        if (state_.load() != static_cast<int>(PlaybackState::Error) &&
            startSeconds > 0.0 && duration > 0.0) {
            const int64_t timestamp = static_cast<int64_t>(
                std::clamp(startSeconds, 0.0, duration) * AV_TIME_BASE);
            result = av_seek_frame(format, -1, timestamp, AVSEEK_FLAG_BACKWARD);
            if (result >= 0) {
                avcodec_flush_buffers(decoder);
            } else {
                SetError("seek", result);
            }
        }

        packet = av_packet_alloc();
        frame = av_frame_alloc();
        if (packet == nullptr || frame == nullptr) {
            SetError("frame-allocation", AVERROR(ENOMEM));
        }

        bool inputEof = false;
        bool outputEof = false;
        std::vector<float> converted;
        uint64_t decodedOutputFrames = 0;
        int decodedFrames = 0;

        while (!stop_.load() &&
               state_.load() != static_cast<int>(PlaybackState::Error)) {
            if (!inputEof) {
                result = av_read_frame(format, packet);
                if (result < 0) {
                    if (result == AVERROR_EOF || avio_feof(format->pb)) {
                        inputEof = true;
                        avcodec_send_packet(decoder, nullptr);
                    } else {
                        SetError("read", result);
                        break;
                    }
                } else {
                    if (packet->stream_index == streamIndex) {
                        result = avcodec_send_packet(decoder, packet);
                        if (result < 0 && result != AVERROR(EAGAIN)) {
                            SetError("decode-send", result);
                            av_packet_unref(packet);
                            break;
                        }
                    }
                    av_packet_unref(packet);
                }
            }

            while (!stop_.load() &&
                   state_.load() != static_cast<int>(PlaybackState::Error)) {
                result = avcodec_receive_frame(decoder, frame);
                if (result == AVERROR(EAGAIN)) {
                    break;
                }
                if (result == AVERROR_EOF) {
                    outputEof = true;
                    break;
                }
                if (result < 0) {
                    SetError("decode-receive", result);
                    break;
                }

                if (startSeconds > 0.0 &&
                    frame->best_effort_timestamp != AV_NOPTS_VALUE) {
                    const double frameSeconds =
                        static_cast<double>(frame->best_effort_timestamp) *
                        av_q2d(stream->time_base);
                    if (frameSeconds + 0.025 < startSeconds) {
                        av_frame_unref(frame);
                        continue;
                    }
                }

                ++decodedFrames;
                if (decodedFrames == 1) {
                    TraceLine(
                        "Decoder first frame samples=" + std::to_string(frame->nb_samples) +
                        " format=" + std::to_string(frame->format) +
                        " rate=" + std::to_string(frame->sample_rate));
                }
                const int maxSamples =
                    swr_get_out_samples(resampler, frame->nb_samples);
                if (maxSamples <= 0) {
                    av_frame_unref(frame);
                    continue;
                }
                converted.resize(
                    static_cast<size_t>(maxSamples) * kOutputChannels);
                uint8_t* outputPlanes[] = {
                    reinterpret_cast<uint8_t*>(converted.data())};
                const int outputSamples = swr_convert(
                    resampler,
                    outputPlanes,
                    maxSamples,
                    const_cast<const uint8_t**>(frame->extended_data),
                    frame->nb_samples);
                av_frame_unref(frame);
                if (outputSamples < 0) {
                    SetError("resample", outputSamples);
                    break;
                }
                if (outputSamples > 0 &&
                    !ring_.Write(
                        converted.data(), static_cast<size_t>(outputSamples))) {
                    break;
                }
                decodedOutputFrames += static_cast<uint64_t>(std::max(0, outputSamples));
                if (decodedFrames == 1) {
                    TraceLine(
                        "Decoder converted frames=" + std::to_string(outputSamples));
                }
                if (decodedFrames % 500 == 0) {
                    TraceLine(
                        "Decoder progress frames=" + std::to_string(decodedFrames) +
                        " output=" + std::to_string(decodedOutputFrames));
                }
            }

            if ((inputEof && outputEof) || stop_.load()) {
                break;
            }
        }

        if (!stop_.load() &&
            state_.load() != static_cast<int>(PlaybackState::Error)) {
            while (!stop_.load()) {
                const int maxSamples = swr_get_out_samples(resampler, 0);
                if (maxSamples <= 0) {
                    break;
                }
                converted.resize(
                    static_cast<size_t>(maxSamples) * kOutputChannels);
                uint8_t* outputPlanes[] = {
                    reinterpret_cast<uint8_t*>(converted.data())};
                const int outputSamples =
                    swr_convert(resampler, outputPlanes, maxSamples, nullptr, 0);
                if (outputSamples <= 0) {
                    break;
                }
                if (!ring_.Write(
                        converted.data(), static_cast<size_t>(outputSamples))) {
                    break;
                }
            }
        }

        ring_.CloseWriter();
        TraceLine(
            "Decoder finished frames=" + std::to_string(decodedFrames) +
            " output=" + std::to_string(decodedOutputFrames) +
            " inputEof=" + std::to_string(inputEof) +
            " outputEof=" + std::to_string(outputEof));
        if (controlEvent_ != nullptr) {
            SetEvent(controlEvent_);
        }

        av_frame_free(&frame);
        av_packet_free(&packet);
        if (resampler != nullptr) {
            swr_free(&resampler);
        }
        av_channel_layout_uninit(&inputLayout);
        av_channel_layout_uninit(&outputLayout);
        if (decoder != nullptr) {
            avcodec_free_context(&decoder);
        }
        if (format != nullptr) {
            avformat_close_input(&format);
        }
    }

    void RenderMain() {
        const HRESULT comResult =
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        const bool shouldUninitializeCom = SUCCEEDED(comResult);

        IMMDeviceEnumerator* enumerator = nullptr;
        IMMDevice* device = nullptr;
        IAudioClient* client = nullptr;
        IAudioRenderClient* renderClient = nullptr;
        WAVEFORMATEX* mixFormat = nullptr;
        SwrContext* deviceResampler = nullptr;
        AVChannelLayout inputLayout{};
        AVChannelLayout outputLayout{};
        HANDLE audioEvent = nullptr;

        auto cleanup = [&] {
            if (audioEvent != nullptr) {
                CloseHandle(audioEvent);
            }
            if (deviceResampler != nullptr) {
                swr_free(&deviceResampler);
            }
            av_channel_layout_uninit(&inputLayout);
            av_channel_layout_uninit(&outputLayout);
            if (mixFormat != nullptr) {
                CoTaskMemFree(mixFormat);
            }
            ReleaseCom(renderClient);
            ReleaseCom(client);
            ReleaseCom(device);
            ReleaseCom(enumerator);
            if (shouldUninitializeCom) {
                CoUninitialize();
            }
        };

        HRESULT hr = CoCreateInstance(
            CLSID_MMDeviceEnumerator,
            nullptr,
            CLSCTX_ALL,
            IID_IMMDeviceEnumerator,
            reinterpret_cast<void**>(&enumerator));
        if (FAILED(hr)) {
            SetError("audio-enumerator", hr);
            cleanup();
            return;
        }
        hr = enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device);
        if (FAILED(hr)) {
            SetError("audio-device", hr);
            cleanup();
            return;
        }
        hr = device->Activate(
            IID_IAudioClient, CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&client));
        if (FAILED(hr)) {
            SetError("audio-client", hr);
            cleanup();
            return;
        }
        hr = client->GetMixFormat(&mixFormat);
        if (FAILED(hr) || mixFormat == nullptr) {
            SetError("audio-format", FAILED(hr) ? hr : E_FAIL);
            cleanup();
            return;
        }

        const AVSampleFormat outputSampleFormat = MixSampleFormat(mixFormat);
        TraceLine(
            "Render format: channels=" + std::to_string(mixFormat->nChannels) +
            " rate=" + std::to_string(mixFormat->nSamplesPerSec) +
            " bits=" + std::to_string(mixFormat->wBitsPerSample) +
            " tag=" + std::to_string(mixFormat->wFormatTag));
        if (outputSampleFormat == AV_SAMPLE_FMT_NONE) {
            SetError("audio-format", E_NOTIMPL);
            cleanup();
            return;
        }

        av_channel_layout_default(&inputLayout, kOutputChannels);
        av_channel_layout_default(&outputLayout, mixFormat->nChannels);
        int result = swr_alloc_set_opts2(
            &deviceResampler,
            &outputLayout,
            outputSampleFormat,
            static_cast<int>(mixFormat->nSamplesPerSec),
            &inputLayout,
            AV_SAMPLE_FMT_FLT,
            kOutputRate,
            0,
            nullptr);
        if (result < 0 || swr_init(deviceResampler) < 0) {
            SetError("audio-resampler", result < 0 ? result : E_FAIL);
            cleanup();
            return;
        }

        audioEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (audioEvent == nullptr) {
            SetError("audio-event", HRESULT_FROM_WIN32(GetLastError()));
            cleanup();
            return;
        }

        const REFERENCE_TIME bufferDuration = 500000;  // 50 ms
        hr = client->Initialize(
            AUDCLNT_SHAREMODE_SHARED,
            AUDCLNT_STREAMFLAGS_EVENTCALLBACK,
            bufferDuration,
            0,
            mixFormat,
            nullptr);
        TraceLine(
            "WASAPI initialize hr=0x" +
            [&] {
                char value[16]{};
                std::snprintf(value, sizeof(value), "%08lx", static_cast<unsigned long>(hr));
                return std::string(value);
            }());
        if (FAILED(hr)) {
            SetError("audio-initialize", hr);
            cleanup();
            return;
        }
        hr = client->SetEventHandle(audioEvent);
        if (FAILED(hr)) {
            SetError("audio-event-handle", hr);
            cleanup();
            return;
        }
        hr = client->GetService(
            IID_IAudioRenderClient,
            reinterpret_cast<void**>(&renderClient));
        if (FAILED(hr)) {
            SetError("audio-render-client", hr);
            cleanup();
            return;
        }

        UINT32 bufferFrames = 0;
        hr = client->GetBufferSize(&bufferFrames);
        if (FAILED(hr)) {
            SetError("audio-buffer-size", hr);
            cleanup();
            return;
        }

        const int bytesPerSample = av_get_bytes_per_sample(outputSampleFormat);
        const int outputFrameBytes =
            bytesPerSample * static_cast<int>(mixFormat->nChannels);
        const int maxPendingFrames =
            std::max(4096, swr_get_out_samples(deviceResampler, 512) + 128);
        std::vector<uint8_t> pending(
            static_cast<size_t>(maxPendingFrames) * outputFrameBytes);
        std::vector<float> source(512 * kOutputChannels);
        size_t pendingFrames = 0;
        size_t pendingOffset = 0;
        bool swrFlushed = false;
        bool sourceExhausted = false;
        bool deviceRunning = false;
        uint64_t submittedFrames = 0;
        uint64_t historyFrame = 0;
        float currentGain = targetVolume_.load();

        auto appendHistory = [&](size_t frames) {
            history_.Write(historyFrame, source.data(), frames);
            historyFrame += frames;
            const float target = targetVolume_.load();
            for (size_t frame = 0; frame < frames; ++frame) {
                currentGain += (target - currentGain) * 0.006f;
                source[frame * kOutputChannels] *= currentGain;
                source[frame * kOutputChannels + 1] *= currentGain;
            }
        };

        auto fillBuffer = [&](UINT32 availableFrames) -> UINT32 {
            if (availableFrames == 0) {
                return 0;
            }
            BYTE* deviceData = nullptr;
            hr = renderClient->GetBuffer(availableFrames, &deviceData);
            if (FAILED(hr)) {
                SetError("audio-get-buffer", hr);
                return 0;
            }

            UINT32 written = 0;
            while (written < availableFrames) {
                if (pendingOffset < pendingFrames) {
                    const size_t availablePending = pendingFrames - pendingOffset;
                    const size_t copyFrames =
                        std::min<size_t>(availablePending, availableFrames - written);
                    std::memcpy(
                        deviceData + static_cast<size_t>(written) * outputFrameBytes,
                        pending.data() + pendingOffset * outputFrameBytes,
                        copyFrames * outputFrameBytes);
                    pendingOffset += copyFrames;
                    written += static_cast<UINT32>(copyFrames);
                    if (pendingOffset == pendingFrames) {
                        pendingOffset = 0;
                        pendingFrames = 0;
                    }
                    continue;
                }

                const size_t inputFrames =
                    ring_.Read(source.data(), source.size() / kOutputChannels);
                if (inputFrames > 0) {
                    appendHistory(inputFrames);
                    uint8_t* outputPlanes[] = {pending.data()};
                    const uint8_t* inputPlanes[] = {
                        reinterpret_cast<const uint8_t*>(source.data())};
                    const int produced = swr_convert(
                        deviceResampler,
                        outputPlanes,
                        maxPendingFrames,
                        inputPlanes,
                        static_cast<int>(inputFrames));
                    if (produced < 0) {
                        SetError("device-resample", produced);
                        break;
                    }
                    pendingFrames = static_cast<size_t>(produced);
                    pendingOffset = 0;
                    continue;
                }

                if (ring_.IsClosed()) {
                    if (!swrFlushed) {
                        uint8_t* outputPlanes[] = {pending.data()};
                        const int produced = swr_convert(
                            deviceResampler,
                            outputPlanes,
                            maxPendingFrames,
                            nullptr,
                            0);
                        swrFlushed = true;
                        if (produced < 0) {
                            SetError("device-flush", produced);
                            break;
                        }
                        pendingFrames = static_cast<size_t>(produced);
                        pendingOffset = 0;
                        if (pendingFrames > 0) {
                            continue;
                        }
                    }
                    sourceExhausted = true;
                }
                break;
            }

            hr = renderClient->ReleaseBuffer(written, 0);
            if (FAILED(hr)) {
                SetError("audio-release-buffer", hr);
                return 0;
            }
            return written;
        };

        auto updatePlayedFrames = [&] {
            UINT32 padding = 0;
            if (SUCCEEDED(client->GetCurrentPadding(&padding))) {
                const uint64_t playedDevice =
                    submittedFrames > padding ? submittedFrames - padding : 0;
                playedFrames_.store(static_cast<uint64_t>(av_rescale(
                    static_cast<int64_t>(playedDevice),
                    kOutputRate,
                    static_cast<int64_t>(mixFormat->nSamplesPerSec))));
            }
        };

        while (!stop_.load() &&
               state_.load() != static_cast<int>(PlaybackState::Error)) {
            if (paused_.load()) {
                updatePlayedFrames();
                if (deviceRunning) {
                    client->Stop();
                    deviceRunning = false;
                }
                if (state_.load() ==
                    static_cast<int>(PlaybackState::Playing)) {
                    SetState(PlaybackState::Paused);
                }
                WaitForSingleObject(controlEvent_, 50);
                continue;
            }

            if (!deviceRunning) {
                SetState(PlaybackState::Loading);
                TraceLine("Render waiting for prebuffer");
                int waitIterations = 0;
                while (!stop_.load() && !paused_.load() &&
                       state_.load() !=
                           static_cast<int>(PlaybackState::Error)) {
                    UINT32 padding = 0;
                    client->GetCurrentPadding(&padding);
                    if (padding >= 2048 || ring_.IsClosed()) {
                        break;
                    }
                    ring_.WaitForFrames(2048, stop_);
                    if (ring_.AvailableFrames() >= 2048 || ring_.IsClosed()) {
                        break;
                    }
                    if (waitIterations++ % 20 == 0) {
                        TraceLine(
                            "Render prebuffer ring=" +
                            std::to_string(ring_.AvailableFrames()) +
                            " closed=" + std::to_string(ring_.IsClosed()));
                    }
                }
                if (stop_.load() || paused_.load() ||
                    state_.load() == static_cast<int>(PlaybackState::Error)) {
                    continue;
                }
                TraceLine("Render prebuffer ready");

                UINT32 padding = 0;
                client->GetCurrentPadding(&padding);
                const UINT32 available = bufferFrames - padding;
                const UINT32 queued = fillBuffer(available);
                submittedFrames += queued;
                if (state_.load() == static_cast<int>(PlaybackState::Error)) {
                    break;
                }
                hr = client->Start();
                if (FAILED(hr)) {
                    SetError("audio-start", hr);
                    break;
                }
                deviceRunning = true;
                SetState(PlaybackState::Playing);
                continue;
            }

            HANDLE handles[] = {audioEvent, controlEvent_};
            WaitForMultipleObjects(2, handles, FALSE, 50);
            if (stop_.load() ||
                state_.load() == static_cast<int>(PlaybackState::Error)) {
                break;
            }
            if (paused_.load()) {
                continue;
            }

            UINT32 padding = 0;
            hr = client->GetCurrentPadding(&padding);
            if (FAILED(hr)) {
                SetError("audio-padding", hr);
                break;
            }
            const uint64_t playedDevice =
                submittedFrames > padding ? submittedFrames - padding : 0;
            const uint64_t played = static_cast<uint64_t>(av_rescale(
                static_cast<int64_t>(playedDevice),
                kOutputRate,
                static_cast<int64_t>(mixFormat->nSamplesPerSec)));
            playedFrames_.store(played);

            const UINT32 available = bufferFrames - padding;
            if (sourceExhausted && available > 0 && playedDevice >= submittedFrames) {
                client->Stop();
                deviceRunning = false;
                double finalDuration = durationSeconds_.load();
                const double elapsed =
                    baseSeconds_.load() +
                    static_cast<double>(played) / kOutputRate;
                if (finalDuration <= 0.0) {
                    durationSeconds_.store(elapsed);
                }
                SetState(PlaybackState::Ended);
                paused_.store(true);
                continue;
            }

            const UINT32 queued = fillBuffer(available);
            submittedFrames += queued;
        }

        updatePlayedFrames();
        cleanup();
    }

    void StopWorkers() {
        if (!stop_.exchange(true)) {
            paused_.store(true);
            ring_.Cancel();
            if (controlEvent_ != nullptr) {
                SetEvent(controlEvent_);
            }
        }

        if (decoderThread_.joinable()) {
            decoderThread_.join();
        }
        if (renderThread_.joinable()) {
            renderThread_.join();
        }
    }

    FloatRing ring_{kDecodeRingFrames};
    AnalysisHistory history_;
    mutable std::mutex metadataMutex_;
    TrackInfo metadata_;
    std::thread decoderThread_;
    std::thread renderThread_;
    HANDLE controlEvent_ = nullptr;

    std::atomic<bool> stop_{false};
    std::atomic<bool> paused_{true};
    std::atomic<int> state_{static_cast<int>(PlaybackState::Idle)};
    std::atomic<double> baseSeconds_{0.0};
    std::atomic<double> durationSeconds_{0.0};
    std::atomic<uint64_t> playedFrames_{0};
    std::atomic<float> targetVolume_{0.72f};
};

class AudioPlayer::LoopbackSession {
public:
    LoopbackSession() = default;

    ~LoopbackSession() {
        stop_.store(true);
        if (thread_.joinable()) {
            thread_.join();
        }
    }

    void Start() {
        thread_ = std::thread(&LoopbackSession::CaptureMain, this);
    }

    PlaybackSnapshot Snapshot() const {
        PlaybackSnapshot snapshot;
        snapshot.state = static_cast<PlaybackState>(state_.load());
        snapshot.systemListening = true;
        return snapshot;
    }

    VisualizationFrame Visualization() const {
        if (state_.load() == static_cast<int>(PlaybackState::Loading)) {
            return {};
        }
        return AnalyzeHistory(history_, capturedFrames_.load());
    }

private:
    void SetError(const char* where, HRESULT error) {
        if (stop_.load()) {
            return;
        }
        char buffer[96]{};
        std::snprintf(
            buffer,
            sizeof(buffer),
            "CryoPlayer loopback: %s: 0x%08lx\n",
            where,
            static_cast<unsigned long>(error));
        TraceLine(buffer);
        state_.store(static_cast<int>(PlaybackState::Error));
    }

    void CaptureMain() {
        const HRESULT comResult =
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        const bool uninitializeCom = SUCCEEDED(comResult);

        IMMDeviceEnumerator* enumerator = nullptr;
        IMMDevice* device = nullptr;
        IAudioClient* client = nullptr;
        IAudioCaptureClient* capture = nullptr;
        WAVEFORMATEX* mixFormat = nullptr;
        SwrContext* resampler = nullptr;
        AVChannelLayout inputLayout{};
        AVChannelLayout outputLayout{};

        auto cleanup = [&] {
            if (resampler != nullptr) {
                swr_free(&resampler);
            }
            av_channel_layout_uninit(&inputLayout);
            av_channel_layout_uninit(&outputLayout);
            if (mixFormat != nullptr) {
                CoTaskMemFree(mixFormat);
            }
            ReleaseCom(capture);
            ReleaseCom(client);
            ReleaseCom(device);
            ReleaseCom(enumerator);
            if (uninitializeCom) {
                CoUninitialize();
            }
        };

        HRESULT hr = CoCreateInstance(
            CLSID_MMDeviceEnumerator,
            nullptr,
            CLSCTX_ALL,
            IID_IMMDeviceEnumerator,
            reinterpret_cast<void**>(&enumerator));
        if (FAILED(hr)) {
            SetError("enumerator", hr);
            cleanup();
            return;
        }
        hr = enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device);
        if (FAILED(hr)) {
            SetError("device", hr);
            cleanup();
            return;
        }
        hr = device->Activate(
            IID_IAudioClient,
            CLSCTX_ALL,
            nullptr,
            reinterpret_cast<void**>(&client));
        if (FAILED(hr)) {
            SetError("client", hr);
            cleanup();
            return;
        }
        hr = client->GetMixFormat(&mixFormat);
        if (FAILED(hr) || mixFormat == nullptr) {
            SetError("format", FAILED(hr) ? hr : E_FAIL);
            cleanup();
            return;
        }
        const AVSampleFormat inputFormat = MixSampleFormat(mixFormat);
        if (inputFormat == AV_SAMPLE_FMT_NONE) {
            SetError("unsupported-format", E_NOTIMPL);
            cleanup();
            return;
        }

        av_channel_layout_default(&outputLayout, kOutputChannels);
        av_channel_layout_default(&inputLayout, mixFormat->nChannels);
        int result = swr_alloc_set_opts2(
            &resampler,
            &outputLayout,
            AV_SAMPLE_FMT_FLT,
            kOutputRate,
            &inputLayout,
            inputFormat,
            static_cast<int>(mixFormat->nSamplesPerSec),
            0,
            nullptr);
        if (result < 0 || swr_init(resampler) < 0) {
            SetError("resampler", result < 0 ? static_cast<HRESULT>(result) : E_FAIL);
            cleanup();
            return;
        }

        const REFERENCE_TIME bufferDuration = 500000;
        hr = client->Initialize(
            AUDCLNT_SHAREMODE_SHARED,
            AUDCLNT_STREAMFLAGS_LOOPBACK,
            bufferDuration,
            0,
            mixFormat,
            nullptr);
        if (FAILED(hr)) {
            SetError("initialize", hr);
            cleanup();
            return;
        }
        hr = client->GetService(
            IID_IAudioCaptureClient,
            reinterpret_cast<void**>(&capture));
        if (FAILED(hr)) {
            SetError("capture-client", hr);
            cleanup();
            return;
        }
        hr = client->Start();
        if (FAILED(hr)) {
            SetError("start", hr);
            cleanup();
            return;
        }

        state_.store(static_cast<int>(PlaybackState::Playing));
        std::vector<uint8_t> silentInput;
        std::vector<float> converted;
        std::vector<float> zeroOutput(kOutputRate / 10 * kOutputChannels, 0.0f);
        auto lastDataAt = std::chrono::steady_clock::now();

        while (!stop_.load()) {
            UINT32 packetFrames = 0;
            hr = capture->GetNextPacketSize(&packetFrames);
            if (FAILED(hr)) {
                SetError("packet-size", hr);
                break;
            }
            bool received = false;
            while (packetFrames > 0 && !stop_.load()) {
                BYTE* data = nullptr;
                UINT32 frames = 0;
                DWORD flags = 0;
                hr = capture->GetBuffer(
                    &data, &frames, &flags, nullptr, nullptr);
                if (FAILED(hr)) {
                    SetError("get-buffer", hr);
                    break;
                }
                if (frames == 0) {
                    capture->ReleaseBuffer(0);
                    break;
                }
                const uint8_t* inputData = data;
                if ((flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0) {
                    silentInput.assign(
                        static_cast<size_t>(frames) * mixFormat->nBlockAlign,
                        0);
                    inputData = silentInput.data();
                }
                const int maxOutput =
                    swr_get_out_samples(resampler, static_cast<int>(frames));
                if (maxOutput <= 0) {
                    capture->ReleaseBuffer(frames);
                    break;
                }
                converted.resize(
                    static_cast<size_t>(maxOutput) * kOutputChannels);
                uint8_t* outputPlanes[] = {
                    reinterpret_cast<uint8_t*>(converted.data())};
                const uint8_t* inputPlanes[] = {inputData};
                const int produced = swr_convert(
                    resampler,
                    outputPlanes,
                    maxOutput,
                    inputPlanes,
                    static_cast<int>(frames));
                if (produced < 0) {
                    capture->ReleaseBuffer(frames);
                    SetError("resample", static_cast<HRESULT>(produced));
                    break;
                }
                if (produced > 0) {
                    history_.Write(
                        capturedFrames_.load(), converted.data(), produced);
                    capturedFrames_.fetch_add(produced);
                }
                capture->ReleaseBuffer(frames);
                received = true;
                lastDataAt = std::chrono::steady_clock::now();
                hr = capture->GetNextPacketSize(&packetFrames);
                if (FAILED(hr)) {
                    SetError("packet-size", hr);
                    break;
                }
            }
            if (state_.load() == static_cast<int>(PlaybackState::Error)) {
                break;
            }
            if (!received) {
                const auto now = std::chrono::steady_clock::now();
                const auto idle = now - lastDataAt;
                if (idle > std::chrono::milliseconds(60)) {
                    const auto capped = std::min(
                        idle,
                        std::chrono::duration_cast<
                            std::chrono::steady_clock::duration>(
                            std::chrono::milliseconds(50)));
                    const size_t frames = std::min(
                        zeroOutput.size() / kOutputChannels,
                        std::max<size_t>(
                            32,
                            static_cast<size_t>(
                                std::chrono::duration_cast<
                                    std::chrono::microseconds>(capped)
                                    .count() *
                                kOutputRate / 1000000)));
                    history_.Write(
                        capturedFrames_.load(), zeroOutput.data(), frames);
                    capturedFrames_.fetch_add(frames);
                    lastDataAt = now;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(8));
            }
        }
        client->Stop();
        cleanup();
    }

    AnalysisHistory history_;
    std::thread thread_;
    std::atomic<bool> stop_{false};
    std::atomic<int> state_{static_cast<int>(PlaybackState::Loading)};
    std::atomic<uint64_t> capturedFrames_{0};
};

AudioPlayer::AudioPlayer() {
    av_log_set_level(AV_LOG_QUIET);
}

AudioPlayer::~AudioPlayer() {
    loopback_.reset();
    session_.reset();
}

bool AudioPlayer::OpenFile(
    const std::wstring& path, double startSeconds, bool play) {
    if (path.empty()) {
        return false;
    }

    const DWORD attributes = GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES ||
        (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        return false;
    }

    if (systemListening_) {
        systemListening_ = false;
        loopback_.reset();
    }

    auto replacement = std::make_unique<Session>(volume_);
    replacement->Start(path, std::max(0.0, startSeconds), play);

    std::unique_ptr<Session> retired;
    {
        retired = std::move(session_);
        session_ = std::move(replacement);
        path_ = path;
    }
    retired.reset();
    return true;
}

void AudioPlayer::TogglePlayPause() {
    if (systemListening_) {
        SetSystemListen(false);
        return;
    }
    if (!session_) {
        return;
    }
    PlaybackSnapshot snapshot = session_->Snapshot();
    if (snapshot.state == PlaybackState::Ended && !path_.empty()) {
        OpenFile(path_, 0.0, true);
        return;
    }
    session_->TogglePause();
}

void AudioPlayer::Stop() {
    if (systemListening_) {
        systemListening_ = false;
        loopback_.reset();
        if (!path_.empty()) {
            OpenFile(path_, 0.0, false);
        }
        return;
    }
    if (!path_.empty()) {
        OpenFile(path_, 0.0, false);
    }
}

void AudioPlayer::Seek(double seconds) {
    if (systemListening_) {
        return;
    }
    if (!session_ || path_.empty()) {
        return;
    }

    PlaybackSnapshot snapshot = session_->Snapshot();
    const double duration = snapshot.durationSeconds;
    const double target =
        duration > 0.0 ? std::clamp(seconds, 0.0, duration) : std::max(0.0, seconds);
    const bool shouldPlay =
        snapshot.state == PlaybackState::Playing ||
        snapshot.state == PlaybackState::Loading;
    OpenFile(path_, target, shouldPlay);
}

void AudioPlayer::SetVolume(float volume) {
    volume_ = std::clamp(volume, 0.0f, 1.0f);
    if (session_) {
        session_->SetVolume(volume_);
    }
}

void AudioPlayer::SetSystemListen(bool enabled) {
    if (enabled == systemListening_) {
        return;
    }
    if (enabled) {
        if (session_) {
            resumePosition_ = session_->Snapshot().positionSeconds;
        }
        session_.reset();
        systemListening_ = true;
        loopback_ = std::make_unique<LoopbackSession>();
        loopback_->Start();
    } else {
        systemListening_ = false;
        loopback_.reset();
        if (!path_.empty()) {
            OpenFile(path_, resumePosition_, true);
        }
    }
}

bool AudioPlayer::SystemListening() const {
    return systemListening_;
}

float AudioPlayer::Volume() const {
    return volume_;
}

PlaybackSnapshot AudioPlayer::Snapshot() const {
    if (systemListening_ && loopback_) {
        return loopback_->Snapshot();
    }
    if (!session_) {
        return {};
    }
    return session_->Snapshot();
}

VisualizationFrame AudioPlayer::Visualization() const {
    if (systemListening_ && loopback_) {
        return loopback_->Visualization();
    }
    if (!session_) {
        return {};
    }
    return session_->Visualization();
}

std::wstring AudioPlayer::Title() const {
    if (systemListening_) {
        return {};
    }
    if (!session_) {
        return {};
    }
    return session_->Title();
}

std::wstring AudioPlayer::Artist() const {
    if (systemListening_) {
        return {};
    }
    if (!session_) {
        return {};
    }
    return session_->Artist();
}

std::wstring AudioPlayer::Album() const {
    if (systemListening_) {
        return {};
    }
    if (!session_) {
        return {};
    }
    return session_->Album();
}

size_t AudioPlayer::CopyCover(
    std::uint8_t* destination,
    size_t capacity) const {
    if (systemListening_ || !session_) {
        return 0;
    }
    return session_->CopyCover(destination, capacity);
}

const std::wstring& AudioPlayer::CurrentPath() const {
    return path_;
}

bool AudioPlayer::HasFile() const {
    return !path_.empty();
}

}  // namespace cryo
