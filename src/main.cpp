#include "player.h"

#include <d2d1.h>
#include <dwrite.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <wincodec.h>
#include <windows.h>
#include <windowsx.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <string>
#include <vector>

namespace {

constexpr wchar_t kWindowClass[] = L"CryoPlayerWindow";
constexpr wchar_t kAppName[] = L"CryoPlayer";
constexpr wchar_t kSettingsKey[] = L"Software\\CryoPlayer";
constexpr UINT kMessageOpenFile = WM_APP + 7;
constexpr UINT_PTR kAnimationTimer = 1;
constexpr UINT_PTR kRedrawTimer = 2;
constexpr DWORD kDarkTitleBarAttribute = 20;
constexpr int kPlaylistVisibleRows = 7;
constexpr float kPlaylistRowHeight = 30.0f;
constexpr float kPlaylistPadding = 4.0f;

D2D1_COLOR_F Color(uint32_t rgb, float alpha = 1.0f) {
    return D2D1::ColorF(
        static_cast<float>((rgb >> 16) & 0xff) / 255.0f,
        static_cast<float>((rgb >> 8) & 0xff) / 255.0f,
        static_cast<float>(rgb & 0xff) / 255.0f,
        alpha);
}
struct Palette {
    D2D1_COLOR_F background;
    D2D1_COLOR_F panel;
    D2D1_COLOR_F panelStroke;
    D2D1_COLOR_F panelInnerStroke;
    D2D1_COLOR_F outerGrid;
    D2D1_COLOR_F panelGrid;
    D2D1_COLOR_F icon;
    D2D1_COLOR_F iconMuted;
    D2D1_COLOR_F accent;
    D2D1_COLOR_F accentStrong;
    D2D1_COLOR_F onAccent;
    D2D1_COLOR_F spectrumFill;
    D2D1_COLOR_F spectrumBright;
    D2D1_COLOR_F spectrumOutline;
    D2D1_COLOR_F spectrumCore;
    D2D1_COLOR_F spectrumTrack;
    D2D1_COLOR_F waveform;
    D2D1_COLOR_F waveformCore;
    D2D1_COLOR_F warm;
    D2D1_COLOR_F track;
    D2D1_COLOR_F hover;
    D2D1_COLOR_F hoverBorder;
    D2D1_COLOR_F error;
};

Palette PaletteFor(int theme) {
    if (theme == 0) {
        return {
            Color(0xECECEC),
            Color(0xFFFFFF),
            Color(0x111111),
            Color(0x888888),
            Color(0x555555, 0.32f),
            Color(0x777777, 0.28f),
            Color(0x111111),
            Color(0x8A8A8A),
            Color(0x181818),
            Color(0x000000),
            Color(0xFFFFFF),
            Color(0x8C8C8C),
            Color(0xF4F4F4),
            Color(0x151515),
            Color(0xFFFFFF),
            Color(0xC7C7C7),
            Color(0x595959),
            Color(0x111111),
            Color(0x4A4A4A),
            Color(0xB8B8B8),
            Color(0xDEDEDE),
            Color(0x111111),
            Color(0xB3263B),
        };
    }
    return {
        Color(0x050505),
        Color(0x000000),
        Color(0x7A7A7A),
        Color(0x333333),
        Color(0x808080, 0.34f),
        Color(0x666666, 0.34f),
        Color(0xF2F2F2),
        Color(0x5C5C5C),
        Color(0xD0D0D0),
        Color(0xFFFFFF),
        Color(0x050505),
        Color(0xA8A8A8),
        Color(0xFFFFFF),
        Color(0x8B8B8B),
        Color(0xFFFFFF),
        Color(0x303030),
        Color(0x888888),
        Color(0xF7F7F7),
        Color(0xC2C2C2),
        Color(0x555555),
        Color(0x1D1D1D),
        Color(0xE8E8E8),
        Color(0xFF4A5A),
    };
}

float DrumTransientGate(float frequency) {
    const float kickOctaves = std::log2(frequency / 88.0f) / 0.90f;
    const float punchOctaves = std::log2(frequency / 230.0f) / 0.55f;
    const float kick = std::exp(-0.5f * kickOctaves * kickOctaves);
    const float punch = 0.35f * std::exp(-0.5f * punchOctaves * punchOctaves);
    return std::clamp(kick + punch, 0.0f, 1.0f);
}

enum class Hit {
    None,
    Stop,
    Previous,
    PlayPause,
    Next,
    Shuffle,
    Repeat,
    Playlist,
    PlaylistRow,
    SystemListen,
    Volume,
    VolumeBar,
    Theme,
    Progress,
};

struct Layout {
    float width = 0.0f;
    float height = 0.0f;
    D2D1_RECT_F metadata{};
    D2D1_RECT_F panel{};
    D2D1_RECT_F controls{};
    D2D1_RECT_F play{};
    D2D1_RECT_F previous{};
    D2D1_RECT_F next{};
    D2D1_RECT_F stop{};
    D2D1_RECT_F shuffle{};
    D2D1_RECT_F repeat{};
    D2D1_RECT_F playlist{};
    D2D1_RECT_F systemListen{};
    D2D1_RECT_F volume{};
    D2D1_RECT_F theme{};
    D2D1_RECT_F progress{};
    D2D1_RECT_F volumeBar{};
    float controlY = 0.0f;
    float progressY = 0.0f;

    static Layout FromSize(float width, float height) {
        Layout layout;
        layout.width = width;
        layout.height = height;
        layout.controlY = height - 30.0f;
        layout.progressY = height - 65.0f;
        const float contentTop = 14.0f;
        const float contentBottom = height - 88.0f;
        const float gap = 14.0f;
        const float distributableWidth = width - 32.0f - gap;
        const float metadataWidth = distributableWidth * 0.38f;
        const float rightEdge = width - 16.0f;
        layout.metadata = D2D1::RectF(
            16.0f, contentTop, 16.0f + metadataWidth, contentBottom);
        layout.panel = D2D1::RectF(
            layout.metadata.right + gap,
            contentTop,
            rightEdge,
            contentBottom);
        const float regionWidth = layout.panel.right - layout.panel.left;
        layout.progress = D2D1::RectF(
            layout.panel.left + 10.0f,
            layout.progressY - 11.0f,
            layout.panel.right - 10.0f,
            layout.progressY + 11.0f);

        const float cluster =
            layout.panel.left +
            regionWidth * (regionWidth < 420.0f ? 0.32f : 0.42f);
        layout.stop = D2D1::RectF(
            cluster - 84.0f, layout.controlY - 17.0f,
            cluster - 50.0f, layout.controlY + 17.0f);
        layout.playlist = D2D1::RectF(
            cluster - 116.0f, layout.controlY - 17.0f,
            cluster - 86.0f, layout.controlY + 17.0f);
        layout.previous = D2D1::RectF(
            cluster - 47.0f, layout.controlY - 17.0f,
            cluster - 13.0f, layout.controlY + 17.0f);
        layout.play = D2D1::RectF(
            cluster - 21.0f, layout.controlY - 21.0f,
            cluster + 21.0f, layout.controlY + 21.0f);
        layout.next = D2D1::RectF(
            cluster + 13.0f, layout.controlY - 17.0f,
            cluster + 47.0f, layout.controlY + 17.0f);

        layout.shuffle = D2D1::RectF(
            rightEdge - 198.0f, layout.controlY - 17.0f,
            rightEdge - 170.0f, layout.controlY + 17.0f);
        layout.repeat = D2D1::RectF(
            rightEdge - 168.0f, layout.controlY - 17.0f,
            rightEdge - 140.0f, layout.controlY + 17.0f);
        layout.systemListen = D2D1::RectF(
            rightEdge - 138.0f, layout.controlY - 17.0f,
            rightEdge - 110.0f, layout.controlY + 17.0f);
        layout.theme = D2D1::RectF(
            rightEdge - 36.0f, layout.controlY - 17.0f,
            rightEdge - 6.0f, layout.controlY + 17.0f);
        layout.volume = D2D1::RectF(
            rightEdge - 68.0f, layout.controlY - 17.0f,
            rightEdge - 40.0f, layout.controlY + 17.0f);
        layout.volumeBar = D2D1::RectF(
            rightEdge - 106.0f, layout.controlY - 10.0f,
            rightEdge - 72.0f, layout.controlY + 10.0f);
        return layout;
    }
};

float RectWidth(const D2D1_RECT_F& rect) {
    return rect.right - rect.left;
}

bool Contains(const D2D1_RECT_F& rect, float x, float y) {
    return x >= rect.left && x <= rect.right && y >= rect.top && y <= rect.bottom;
}

std::wstring LowerExtension(const std::filesystem::path& path) {
    std::wstring extension = path.extension().wstring();
    if (extension.size() < 2) {
        return {};
    }
    CharLowerBuffW(extension.data(), static_cast<DWORD>(extension.size()));
    return extension;
}

bool IsSupportedMedia(const std::filesystem::path& path) {
    static const std::array<const wchar_t*, 30> extensions = {
        L".mp3", L".wav", L".flac", L".aac", L".m4a", L".wma", L".ogg",
        L".oga", L".opus", L".ape", L".mp4", L".m4v", L".mkv", L".mov",
        L".mka", L".ac3", L".aif", L".aiff", L".aifc", L".eac3", L".asf",
        L".m4b", L".webm", L".caf", L".w64", L".wv", L".tak", L".dsf",
        L".loas", L".latm",
    };
    const std::wstring extension = LowerExtension(path);
    return std::any_of(
        extensions.begin(), extensions.end(),
        [&](const wchar_t* item) { return extension == item; });
}

int CompareFileNames(const std::wstring& left, const std::wstring& right) {
    return CompareStringOrdinal(
               left.data(), static_cast<int>(left.size()),
               right.data(), static_cast<int>(right.size()), TRUE) -
           CSTR_EQUAL;
}

std::filesystem::path NormalizePath(const std::filesystem::path& input) {
    std::error_code error;
    std::filesystem::path normalized = std::filesystem::weakly_canonical(input, error);
    if (error) {
        normalized = std::filesystem::absolute(input, error);
    }
    return normalized;
}

std::vector<std::filesystem::path> EnumerateMediaFiles(
    const std::filesystem::path& directory) {
    std::vector<std::filesystem::path> files;
    std::error_code error;
    std::filesystem::directory_iterator iterator(
        directory, std::filesystem::directory_options::skip_permission_denied, error);
    const std::filesystem::directory_iterator end;
    while (!error && iterator != end) {
        std::error_code entryError;
        if (iterator->is_regular_file(entryError) && !entryError &&
            IsSupportedMedia(iterator->path())) {
            files.push_back(NormalizePath(iterator->path()));
        }
        iterator.increment(error);
    }
    std::sort(files.begin(), files.end(), [](const auto& left, const auto& right) {
        return CompareFileNames(left.filename().wstring(), right.filename().wstring()) < 0;
    });
    return files;
}

std::vector<std::uint8_t> ReadBinaryFile(
    const std::filesystem::path& path,
    size_t maximumBytes = 32 * 1024 * 1024) {
    std::error_code error;
    const auto size = std::filesystem::file_size(path, error);
    if (error || size == 0 || size > maximumBytes) {
        return {};
    }
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return {};
    }
    std::vector<std::uint8_t> bytes(static_cast<size_t>(size));
    file.read(
        reinterpret_cast<char*>(bytes.data()),
        static_cast<std::streamsize>(bytes.size()));
    if (!file) {
        return {};
    }
    return bytes;
}

class PlayerWindow {
public:
    PlayerWindow() = default;
    ~PlayerWindow() {
        DiscardDeviceResources();
        ReleaseDeviceIndependentResources();
    }

    bool Create(HINSTANCE instance, const std::wstring& initialFile) {
        initialFile_ = initialFile;
        LoadSettings();
        player_.SetVolume(muted_ ? 0.0f : volume_);

        WNDCLASSEXW windowClass{};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.style = CS_HREDRAW | CS_VREDRAW;
        windowClass.lpfnWndProc = WindowProc;
        windowClass.hInstance = instance;
        windowClass.hIcon = static_cast<HICON>(
            LoadImageW(
                instance,
                MAKEINTRESOURCEW(101),
                IMAGE_ICON,
                0,
                0,
                LR_DEFAULTSIZE));
        if (windowClass.hIcon == nullptr) {
            windowClass.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
        }
        windowClass.hIconSm = windowClass.hIcon;
        windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        windowClass.lpszClassName = kWindowClass;
        if (RegisterClassExW(&windowClass) == 0) {
            return false;
        }

        const UINT dpi = GetDpiForSystem();
        RECT rectangle{0, 0, MulDiv(760, dpi, 96), MulDiv(356, dpi, 96)};
        AdjustWindowRectExForDpi(
            &rectangle, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);

        const int width = rectangle.right - rectangle.left;
        const int height = rectangle.bottom - rectangle.top;
        const int workWidth = GetSystemMetrics(SM_CXSCREEN);
        const int workHeight = GetSystemMetrics(SM_CYSCREEN);
        const int left = std::max(0, (workWidth - width) / 2);
        const int top = std::max(0, (workHeight - height) / 2);

        window_ = CreateWindowExW(
            WS_EX_ACCEPTFILES,
            kWindowClass,
            kAppName,
            WS_OVERLAPPEDWINDOW,
            left,
            top,
            width,
            height,
            nullptr,
            nullptr,
            instance,
            this);
        if (window_ == nullptr) {
            return false;
        }

        DragAcceptFiles(window_, TRUE);
        ShowWindow(window_, SW_SHOW);
        UpdateWindow(window_);
        SetTimer(window_, kRedrawTimer, 16, nullptr);
        if (!initialFile_.empty()) {
            PostMessageW(window_, kMessageOpenFile, 0, 0);
        }
        return true;
    }

    int Run() {
        MSG message{};
        while (GetMessageW(&message, nullptr, 0, 0) > 0) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        return static_cast<int>(message.wParam);
    }

private:
    enum class RepeatMode : int {
        Off = 0,
        All = 1,
        One = 2,
    };

    static LRESULT CALLBACK WindowProc(
        HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        PlayerWindow* self = nullptr;
        if (message == WM_NCCREATE) {
            const auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
            self = static_cast<PlayerWindow*>(create->lpCreateParams);
            self->window_ = window;
            SetWindowLongPtrW(
                window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        } else {
            self = reinterpret_cast<PlayerWindow*>(
                GetWindowLongPtrW(window, GWLP_USERDATA));
        }
        if (self != nullptr) {
            return self->HandleMessage(message, wParam, lParam);
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    LRESULT HandleMessage(UINT message, WPARAM wParam, LPARAM lParam) {
        switch (message) {
        case WM_CREATE:
            CreateDeviceIndependentResources();
            ApplyTitleBarTheme();
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT paint{};
            BeginPaint(window_, &paint);
            Paint();
            EndPaint(window_, &paint);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_SIZE:
            if (renderTarget_ != nullptr) {
                renderTarget_->Resize(D2D1::SizeU(LOWORD(lParam), HIWORD(lParam)));
            }
            InvalidateRect(window_, nullptr, FALSE);
            return 0;
        case WM_GETMINMAXINFO: {
            auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
            const UINT dpi = window_ != nullptr ? GetDpiForWindow(window_) : 96;
            info->ptMinTrackSize.x = MulDiv(640, dpi, 96);
            info->ptMinTrackSize.y = MulDiv(350, dpi, 96);
            return 0;
        }
        case WM_DPICHANGED: {
            const auto* suggested = reinterpret_cast<RECT*>(lParam);
            SetWindowPos(
                window_,
                nullptr,
                suggested->left,
                suggested->top,
                suggested->right - suggested->left,
                suggested->bottom - suggested->top,
                SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case kMessageOpenFile:
            if (!initialFile_.empty()) {
                OpenPath(initialFile_, true);
                initialFile_.clear();
            }
            return 0;
        case WM_COPYDATA: {
            const auto* copy = reinterpret_cast<COPYDATASTRUCT*>(lParam);
            if (copy != nullptr && copy->dwData == 1 && copy->lpData != nullptr &&
                copy->cbData >= sizeof(wchar_t)) {
                std::wstring path(
                    static_cast<const wchar_t*>(copy->lpData),
                    copy->cbData / sizeof(wchar_t));
                while (!path.empty() && path.back() == L'\0') {
                    path.pop_back();
                }
                OpenPath(path, true);
                if (IsIconic(window_)) {
                    ShowWindow(window_, SW_RESTORE);
                }
                SetForegroundWindow(window_);
                return TRUE;
            }
            return FALSE;
        }
        case WM_DROPFILES: {
            const HDROP drop = reinterpret_cast<HDROP>(wParam);
            const UINT length = DragQueryFileW(drop, 0, nullptr, 0);
            if (length > 0) {
                std::wstring path(length + 1, L'\0');
                DragQueryFileW(drop, 0, path.data(), length + 1);
                path.resize(length);
                OpenPath(path, true);
            }
            DragFinish(drop);
            return 0;
        }
        case WM_TIMER:
            if (wParam == kRedrawTimer) {
                Tick();
            }
            return 0;
        case WM_MOUSEWHEEL:
            if (playlistOpen_) {
                const int steps = GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA;
                const int maximumScroll =
                    std::max(0, static_cast<int>(playlist_.size()) - kPlaylistVisibleRows);
                playlistScroll_ = std::clamp(
                    playlistScroll_ - steps, 0, maximumScroll);
                playlistHoverIndex_ = -1;
                InvalidateRect(window_, nullptr, FALSE);
                return 0;
            }
            break;
        case WM_MOUSEMOVE: {
            const float x = ToDipX(GET_X_LPARAM(lParam));
            const float y = ToDipY(GET_Y_LPARAM(lParam));
            if (draggingProgress_) {
                UpdateProgressDrag(x);
            } else if (draggingVolume_) {
                UpdateVolumeDrag(x);
            } else {
                const Hit nextHit = HitTest(x, y);
                const int nextPlaylistHover =
                    playlistOpen_
                        ? PlaylistRowAt(CurrentLayout(), x, y)
                        : -1;
                if (nextHit != hot_ ||
                    nextPlaylistHover != playlistHoverIndex_) {
                    hot_ = nextHit;
                    playlistHoverIndex_ = nextPlaylistHover;
                    InvalidateRect(window_, nullptr, FALSE);
                }
            }
            TrackMouseEventOnce();
            return 0;
        }
        case WM_MOUSELEAVE:
            trackingMouse_ = false;
            if (!draggingProgress_ && !draggingVolume_ &&
                (hot_ != Hit::None || playlistHoverIndex_ >= 0)) {
                hot_ = Hit::None;
                playlistHoverIndex_ = -1;
                InvalidateRect(window_, nullptr, FALSE);
            }
            return 0;
        case WM_LBUTTONDOWN:
            SetFocus(window_);
            BeginPointerAction(
                ToDipX(GET_X_LPARAM(lParam)), ToDipY(GET_Y_LPARAM(lParam)));
            return 0;
        case WM_LBUTTONUP:
            EndPointerAction(
                ToDipX(GET_X_LPARAM(lParam)), ToDipY(GET_Y_LPARAM(lParam)));
            return 0;
        case WM_CAPTURECHANGED:
            draggingProgress_ = false;
            draggingVolume_ = false;
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lParam) == HTCLIENT && hot_ != Hit::None) {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
            break;
        case WM_KEYDOWN:
            HandleKeyDown(wParam);
            return 0;
        case WM_CLOSE:
            SaveSettings();
            DestroyWindow(window_);
            return 0;
        case WM_DESTROY:
            KillTimer(window_, kAnimationTimer);
            KillTimer(window_, kRedrawTimer);
            PostQuitMessage(0);
            return 0;
        default:
            break;
        }
        return DefWindowProcW(window_, message, wParam, lParam);
    }

    void CreateDeviceIndependentResources() {
        if (SUCCEEDED(D2D1CreateFactory(
                D2D1_FACTORY_TYPE_SINGLE_THREADED, &factory_))) {
            CreateTriangle(playGeometry_);
            CreateTriangle(previousGeometry_);
            CreateTriangle(nextGeometry_);
            CreateSpeaker(speakerGeometry_);
            CreateThemeGeometry(themeGeometry_);
            CreateDiamond(diamondGeometry_);
            CreateShuffleGeometry(shuffleGeometry_);
            CreateRepeatGeometry(repeatGeometry_);
            const D2D1_STROKE_STYLE_PROPERTIES dottedProperties =
                D2D1::StrokeStyleProperties(
                    D2D1_CAP_STYLE_FLAT,
                    D2D1_CAP_STYLE_FLAT,
                    D2D1_CAP_STYLE_FLAT,
                    D2D1_LINE_JOIN_BEVEL,
                    1.0f,
                    D2D1_DASH_STYLE_DOT,
                    0.0f);
            factory_->CreateStrokeStyle(
                &dottedProperties, nullptr, 0, &dottedStroke_);
            const D2D1_STROKE_STYLE_PROPERTIES roundProperties =
                D2D1::StrokeStyleProperties(
                    D2D1_CAP_STYLE_ROUND,
                    D2D1_CAP_STYLE_ROUND,
                    D2D1_CAP_STYLE_ROUND,
                    D2D1_LINE_JOIN_ROUND,
                    1.0f,
                    D2D1_DASH_STYLE_SOLID,
                    0.0f);
            factory_->CreateStrokeStyle(
                &roundProperties, nullptr, 0, &roundStroke_);
            brush_ = nullptr;
        }
        if (SUCCEEDED(DWriteCreateFactory(
                DWRITE_FACTORY_TYPE_SHARED,
                __uuidof(IDWriteFactory),
                reinterpret_cast<IUnknown**>(&writeFactory_)))) {
            const auto createFormat = [&](float size,
                                          DWRITE_FONT_WEIGHT weight,
                                          IDWriteTextFormat** destination) {
                if (SUCCEEDED(writeFactory_->CreateTextFormat(
                        L"Segoe UI",
                        nullptr,
                        weight,
                        DWRITE_FONT_STYLE_NORMAL,
                        DWRITE_FONT_STRETCH_NORMAL,
                        size,
                        L"zh-CN",
                        destination)) &&
                    *destination != nullptr) {
                    (*destination)->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
                    (*destination)->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
                    (*destination)->SetParagraphAlignment(
                        DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
                }
            };
            createFormat(18.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, &titleFormat_);
            createFormat(13.0f, DWRITE_FONT_WEIGHT_NORMAL, &artistFormat_);
            createFormat(12.0f, DWRITE_FONT_WEIGHT_NORMAL, &albumFormat_);
            createFormat(12.5f, DWRITE_FONT_WEIGHT_NORMAL, &playlistFormat_);
            if (playlistFormat_ != nullptr) {
                playlistFormat_->SetParagraphAlignment(
                    DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            }
        }
    }

    void DiscardDeviceResources() {
        if (shadowGradient_ != nullptr) {
            shadowGradient_->Release();
            shadowGradient_ = nullptr;
            shadowGradientTheme_ = -1;
        }
        if (coverBitmap_ != nullptr) {
            coverBitmap_->Release();
            coverBitmap_ = nullptr;
            coverDirty_ = !trackInfo_.cover.empty();
        }
        if (brush_ != nullptr) {
            brush_->Release();
            brush_ = nullptr;
        }
        if (renderTarget_ != nullptr) {
            renderTarget_->Release();
            renderTarget_ = nullptr;
        }
    }

    void ReleaseDeviceIndependentResources() {
        const auto release = [](auto*& resource) {
            if (resource != nullptr) {
                resource->Release();
                resource = nullptr;
            }
        };
        release(brush_);
        release(renderTarget_);
        release(playGeometry_);
        release(previousGeometry_);
        release(nextGeometry_);
        release(speakerGeometry_);
        release(themeGeometry_);
        release(diamondGeometry_);
        release(shuffleGeometry_);
        release(repeatGeometry_);
        release(dottedStroke_);
        release(roundStroke_);
        release(titleFormat_);
        release(artistFormat_);
        release(albumFormat_);
        release(playlistFormat_);
        release(writeFactory_);
        release(factory_);
    }

    void CreateTriangle(ID2D1PathGeometry*& geometry) {
        if (factory_ == nullptr ||
            FAILED(factory_->CreatePathGeometry(&geometry))) {
            return;
        }
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(geometry->Open(&sink))) {
            const D2D1_POINT_2F topCorner = D2D1::Point2F(-0.38f, -0.55f);
            const D2D1_POINT_2F tipCorner = D2D1::Point2F(0.52f, 0.0f);
            const D2D1_POINT_2F bottomCorner = D2D1::Point2F(-0.38f, 0.55f);
            sink->BeginFigure(
                D2D1::Point2F(-0.38f, -0.36f),
                D2D1_FIGURE_BEGIN_FILLED);
            sink->AddQuadraticBezier(
                D2D1::QuadraticBezierSegment(
                    topCorner,
                    D2D1::Point2F(-0.22f, -0.46f)));
            sink->AddLine(D2D1::Point2F(0.31f, -0.15f));
            sink->AddQuadraticBezier(
                D2D1::QuadraticBezierSegment(
                    tipCorner,
                    D2D1::Point2F(0.31f, 0.15f)));
            sink->AddLine(D2D1::Point2F(-0.22f, 0.46f));
            sink->AddQuadraticBezier(
                D2D1::QuadraticBezierSegment(
                    bottomCorner,
                    D2D1::Point2F(-0.38f, 0.36f)));
            sink->AddLine(D2D1::Point2F(-0.38f, -0.36f));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            sink->Release();
        }
    }

    void CreateSpeaker(ID2D1PathGeometry*& geometry) {
        if (factory_ == nullptr ||
            FAILED(factory_->CreatePathGeometry(&geometry))) {
            return;
        }
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(geometry->Open(&sink))) {
            sink->BeginFigure(
                D2D1::Point2F(-0.66f, -0.18f),
                D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLine(D2D1::Point2F(-0.42f, -0.18f));
            sink->AddQuadraticBezier(
                D2D1::QuadraticBezierSegment(
                    D2D1::Point2F(-0.32f, -0.18f),
                    D2D1::Point2F(-0.22f, -0.27f)));
            sink->AddLine(D2D1::Point2F(0.02f, -0.52f));
            sink->AddQuadraticBezier(
                D2D1::QuadraticBezierSegment(
                    D2D1::Point2F(0.10f, -0.58f),
                    D2D1::Point2F(0.10f, -0.47f)));
            sink->AddLine(D2D1::Point2F(0.10f, 0.47f));
            sink->AddQuadraticBezier(
                D2D1::QuadraticBezierSegment(
                    D2D1::Point2F(0.10f, 0.58f),
                    D2D1::Point2F(0.02f, 0.52f)));
            sink->AddLine(D2D1::Point2F(-0.22f, 0.27f));
            sink->AddQuadraticBezier(
                D2D1::QuadraticBezierSegment(
                    D2D1::Point2F(-0.32f, 0.18f),
                    D2D1::Point2F(-0.42f, 0.18f)));
            sink->AddLine(D2D1::Point2F(-0.66f, 0.18f));
            sink->AddQuadraticBezier(
                D2D1::QuadraticBezierSegment(
                    D2D1::Point2F(-0.76f, 0.18f),
                    D2D1::Point2F(-0.76f, 0.08f)));
            sink->AddLine(D2D1::Point2F(-0.76f, -0.08f));
            sink->AddQuadraticBezier(
                D2D1::QuadraticBezierSegment(
                    D2D1::Point2F(-0.76f, -0.18f),
                    D2D1::Point2F(-0.66f, -0.18f)));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            sink->Release();
        }
    }

    void CreateDiamond(ID2D1PathGeometry*& geometry) {
        if (factory_ == nullptr ||
            FAILED(factory_->CreatePathGeometry(&geometry))) {
            return;
        }
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(geometry->Open(&sink))) {
            sink->BeginFigure(D2D1::Point2F(0.0f, -1.0f), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLine(D2D1::Point2F(1.0f, 0.0f));
            sink->AddLine(D2D1::Point2F(0.0f, 1.0f));
            sink->AddLine(D2D1::Point2F(-1.0f, 0.0f));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            sink->Release();
        }
    }

    void CreateShuffleGeometry(ID2D1PathGeometry*& geometry) {
        if (factory_ == nullptr ||
            FAILED(factory_->CreatePathGeometry(&geometry))) {
            return;
        }
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(geometry->Open(&sink))) {
            sink->BeginFigure(
                D2D1::Point2F(-0.78f, 0.34f),
                D2D1_FIGURE_BEGIN_FILLED);
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(-0.40f, 0.34f),
                D2D1::Point2F(-0.24f, -0.34f),
                D2D1::Point2F(0.36f, -0.34f)));
            sink->EndFigure(D2D1_FIGURE_END_OPEN);

            sink->BeginFigure(
                D2D1::Point2F(-0.78f, -0.34f),
                D2D1_FIGURE_BEGIN_FILLED);
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(-0.40f, -0.34f),
                D2D1::Point2F(-0.24f, 0.34f),
                D2D1::Point2F(0.36f, 0.34f)));
            sink->EndFigure(D2D1_FIGURE_END_OPEN);
            sink->Close();
            sink->Release();
        }
    }

    void CreateRepeatGeometry(ID2D1PathGeometry*& geometry) {
        if (factory_ == nullptr ||
            FAILED(factory_->CreatePathGeometry(&geometry))) {
            return;
        }
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(geometry->Open(&sink))) {
            sink->BeginFigure(
                D2D1::Point2F(-0.32f, 0.34f),
                D2D1_FIGURE_BEGIN_FILLED);
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(-0.72f, 0.34f),
                D2D1::Point2F(-0.72f, -0.34f),
                D2D1::Point2F(-0.32f, -0.34f)));
            sink->AddLine(D2D1::Point2F(0.36f, -0.34f));
            sink->EndFigure(D2D1_FIGURE_END_OPEN);

            sink->BeginFigure(
                D2D1::Point2F(0.32f, -0.34f),
                D2D1_FIGURE_BEGIN_FILLED);
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(0.72f, -0.34f),
                D2D1::Point2F(0.72f, 0.34f),
                D2D1::Point2F(0.32f, 0.34f)));
            sink->AddLine(D2D1::Point2F(-0.36f, 0.34f));
            sink->EndFigure(D2D1_FIGURE_END_OPEN);
            sink->Close();
            sink->Release();
        }
    }

    void CreateThemeGeometry(ID2D1PathGeometry*& geometry) {
        if (factory_ == nullptr ||
            FAILED(factory_->CreatePathGeometry(&geometry))) {
            return;
        }
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(geometry->Open(&sink))) {
            sink->BeginFigure(D2D1::Point2F(0.0f, -0.68f), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddArc(D2D1::ArcSegment(
                D2D1::Point2F(0.0f, 0.68f),
                D2D1::SizeF(0.68f, 0.68f),
                0.0f,
                D2D1_SWEEP_DIRECTION_CLOCKWISE,
                D2D1_ARC_SIZE_SMALL));
            sink->AddArc(D2D1::ArcSegment(
                D2D1::Point2F(0.0f, -0.68f),
                D2D1::SizeF(0.68f, 0.68f),
                0.0f,
                D2D1_SWEEP_DIRECTION_CLOCKWISE,
                D2D1_ARC_SIZE_LARGE));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            sink->Release();
        }
    }

    bool EnsureDeviceResources() {
        if (renderTarget_ != nullptr) {
            return true;
        }
        if (factory_ == nullptr) {
            return false;
        }
        RECT client{};
        GetClientRect(window_, &client);
        const D2D1_SIZE_U size = D2D1::SizeU(
            static_cast<UINT32>(client.right - client.left),
            static_cast<UINT32>(client.bottom - client.top));
        const HRESULT result = factory_->CreateHwndRenderTarget(
            D2D1::RenderTargetProperties(),
            D2D1::HwndRenderTargetProperties(window_, size),
            &renderTarget_);
        if (FAILED(result)) {
            return false;
        }
        renderTarget_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        return SUCCEEDED(
            renderTarget_->CreateSolidColorBrush(
                Color(0x000000), &brush_));
    }

    bool EnsureShadowGradient(const Palette& palette) {
        if (shadowGradient_ != nullptr && shadowGradientTheme_ == theme_) {
            return true;
        }
        if (shadowGradient_ != nullptr) {
            shadowGradient_->Release();
            shadowGradient_ = nullptr;
        }
        const D2D1_COLOR_F base = palette.spectrumFill;
        const auto stop = [&](float position, float alpha) {
            D2D1_COLOR_F color = base;
            color.a = alpha;
            return D2D1_GRADIENT_STOP{position, color};
        };
        const D2D1_GRADIENT_STOP stops[] = {
            stop(0.0f, 0.015f),
            stop(0.20f, 0.085f),
            stop(0.56f, 0.30f),
            stop(1.0f, 0.74f),
        };
        ID2D1GradientStopCollection* collection = nullptr;
        const HRESULT hr = renderTarget_->CreateGradientStopCollection(
            stops,
            static_cast<UINT32>(sizeof(stops) / sizeof(stops[0])),
            D2D1_GAMMA_2_2,
            D2D1_EXTEND_MODE_CLAMP,
            &collection);
        if (FAILED(hr)) {
            return false;
        }
        const HRESULT brushResult = renderTarget_->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(
                D2D1::Point2F(0.0f, 0.0f),
                D2D1::Point2F(0.0f, 1.0f)),
            collection,
            &shadowGradient_);
        collection->Release();
        shadowGradientTheme_ = theme_;
        return SUCCEEDED(brushResult) && shadowGradient_ != nullptr;
    }

    bool DecodeEmbeddedCover() {
        if (trackInfo_.cover.empty() || renderTarget_ == nullptr) {
            return false;
        }
        IWICImagingFactory* wicFactory = nullptr;
        IWICStream* stream = nullptr;
        IWICBitmapDecoder* decoder = nullptr;
        IWICBitmapFrameDecode* frame = nullptr;
        IWICFormatConverter* converter = nullptr;
        ID2D1Bitmap* bitmap = nullptr;

        auto releaseAll = [&] {
            if (converter != nullptr) {
                converter->Release();
            }
            if (frame != nullptr) {
                frame->Release();
            }
            if (decoder != nullptr) {
                decoder->Release();
            }
            if (stream != nullptr) {
                stream->Release();
            }
            if (wicFactory != nullptr) {
                wicFactory->Release();
            }
        };

        HRESULT hr = CoCreateInstance(
            CLSID_WICImagingFactory,
            nullptr,
            CLSCTX_INPROC_SERVER,
            IID_IWICImagingFactory,
            reinterpret_cast<void**>(&wicFactory));
        if (SUCCEEDED(hr)) {
            hr = wicFactory->CreateStream(&stream);
        }
        if (SUCCEEDED(hr)) {
            hr = stream->InitializeFromMemory(
                const_cast<BYTE*>(
                    reinterpret_cast<const BYTE*>(trackInfo_.cover.data())),
                static_cast<DWORD>(trackInfo_.cover.size()));
        }
        if (SUCCEEDED(hr)) {
            hr = wicFactory->CreateDecoderFromStream(
                stream,
                nullptr,
                WICDecodeMetadataCacheOnLoad,
                &decoder);
        }
        if (SUCCEEDED(hr)) {
            hr = decoder->GetFrame(0, &frame);
        }
        if (SUCCEEDED(hr)) {
            hr = wicFactory->CreateFormatConverter(&converter);
        }
        if (SUCCEEDED(hr)) {
            hr = converter->Initialize(
                frame,
                GUID_WICPixelFormat32bppPBGRA,
                WICBitmapDitherTypeNone,
                nullptr,
                0.0,
                WICBitmapPaletteTypeCustom);
        }
        if (SUCCEEDED(hr)) {
            hr = renderTarget_->CreateBitmapFromWicBitmap(
                converter, nullptr, &bitmap);
        }
        releaseAll();
        if (FAILED(hr) || bitmap == nullptr) {
            if (bitmap != nullptr) {
                bitmap->Release();
            }
            return false;
        }
        coverBitmap_ = bitmap;
        return true;
    }

    void EnsureCoverBitmap() {
        if (!coverDirty_) {
            return;
        }
        coverDirty_ = false;
        if (coverBitmap_ != nullptr) {
            coverBitmap_->Release();
            coverBitmap_ = nullptr;
        }
        DecodeEmbeddedCover();
    }

    void DrawMetadata(const Layout& layout, const Palette& palette) {
        const float width = layout.metadata.right - layout.metadata.left;
        const float height = layout.metadata.bottom - layout.metadata.top;
        if (width < 120.0f || height < 120.0f) {
            return;
        }

        const float coverSize = std::clamp(
            std::min(width - 32.0f, height * 0.58f),
            96.0f,
            154.0f);
        const float coverLeft =
            layout.metadata.left + (width - coverSize) * 0.5f;
        const float coverTop = layout.metadata.top;
        const D2D1_RECT_F coverRect = D2D1::RectF(
            coverLeft,
            coverTop,
            coverLeft + coverSize,
            coverTop + coverSize);

        if (coverBitmap_ != nullptr) {
            const D2D1_SIZE_U pixelSize = coverBitmap_->GetPixelSize();
            const UINT32 pixelWidth = pixelSize.width;
            const UINT32 pixelHeight = pixelSize.height;
            D2D1_RECT_F source{};
            if (pixelWidth > 0 && pixelHeight > 0) {
                const float sourceSize =
                    static_cast<float>(std::min(pixelWidth, pixelHeight));
                const float sourceLeft =
                    (static_cast<float>(pixelWidth) - sourceSize) * 0.5f;
                const float sourceTop =
                    (static_cast<float>(pixelHeight) - sourceSize) * 0.5f;
                source = D2D1::RectF(
                    sourceLeft,
                    sourceTop,
                    sourceLeft + sourceSize,
                    sourceTop + sourceSize);
            }
            renderTarget_->DrawBitmap(
                coverBitmap_,
                coverRect,
                1.0f,
                D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,
                pixelWidth > 0 && pixelHeight > 0 ? &source : nullptr);
        } else {
            SetColor(palette.hover);
            renderTarget_->FillRectangle(coverRect, brush_);
            const std::array<float, 7> heights = {
                0.22f, 0.48f, 0.74f, 0.56f, 0.86f, 0.43f, 0.27f};
            const float pitch = coverSize / 13.0f;
            const float barWidth = pitch * 0.52f;
            for (int index = 0; index < static_cast<int>(heights.size()); ++index) {
                const float x =
                    coverLeft + coverSize * 0.5f +
                    (static_cast<float>(index) - 3.0f) * pitch -
                    barWidth * 0.5f;
                const float barHeight =
                    heights[static_cast<size_t>(index)] * coverSize * 0.58f;
                const float bottom = coverTop + coverSize * 0.72f;
                SetColor(
                    index == 4 ? palette.icon : palette.iconMuted,
                    0.92f);
                renderTarget_->FillRectangle(
                    D2D1::RectF(
                        x,
                        bottom - barHeight,
                        x + barWidth,
                        bottom),
                    brush_);
            }
        }
        SetColor(palette.panelStroke, 0.86f);
        renderTarget_->DrawRectangle(coverRect, brush_, 1.0f);

        const float textTop = coverTop + coverSize + 11.0f;
        const float textBottom = layout.metadata.bottom;
        if (textBottom - textTop < 18.0f) {
            return;
        }
        const D2D1_RECT_F clipRect = D2D1::RectF(
            layout.metadata.left,
            textTop,
            layout.metadata.right,
            textBottom);
        renderTarget_->PushAxisAlignedClip(
            clipRect, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

        float lineTop = textTop;
        if (titleFormat_ != nullptr && !trackInfo_.title.empty()) {
            SetColor(palette.icon);
            renderTarget_->DrawText(
                trackInfo_.title.c_str(),
                static_cast<UINT32>(trackInfo_.title.size()),
                titleFormat_,
                D2D1::RectF(
                    layout.metadata.left + 4.0f,
                    lineTop,
                    layout.metadata.right - 4.0f,
                    lineTop + 26.0f),
                brush_,
                D2D1_DRAW_TEXT_OPTIONS_CLIP,
                DWRITE_MEASURING_MODE_NATURAL);
            lineTop += 28.0f;
        }
        if (artistFormat_ != nullptr && !trackInfo_.artist.empty()) {
            SetColor(palette.icon, 0.86f);
            renderTarget_->DrawText(
                trackInfo_.artist.c_str(),
                static_cast<UINT32>(trackInfo_.artist.size()),
                artistFormat_,
                D2D1::RectF(
                    layout.metadata.left + 4.0f,
                    lineTop,
                    layout.metadata.right - 4.0f,
                    lineTop + 20.0f),
                brush_,
                D2D1_DRAW_TEXT_OPTIONS_CLIP,
                DWRITE_MEASURING_MODE_NATURAL);
            lineTop += 20.0f;
        }
        if (albumFormat_ != nullptr && !trackInfo_.album.empty() &&
            lineTop + 18.0f <= textBottom) {
            SetColor(palette.iconMuted);
            renderTarget_->DrawText(
                trackInfo_.album.c_str(),
                static_cast<UINT32>(trackInfo_.album.size()),
                albumFormat_,
                D2D1::RectF(
                    layout.metadata.left + 4.0f,
                    lineTop,
                    layout.metadata.right - 4.0f,
                    lineTop + 18.0f),
                brush_,
                D2D1_DRAW_TEXT_OPTIONS_CLIP,
                DWRITE_MEASURING_MODE_NATURAL);
        }
        renderTarget_->PopAxisAlignedClip();
    }

    void Paint() {
        if (!EnsureDeviceResources()) {
            return;
        }
        EnsureCoverBitmap();
        renderTarget_->BeginDraw();
        renderTarget_->SetTransform(D2D1::Matrix3x2F::Identity());

        const D2D1_SIZE_F size = renderTarget_->GetSize();
        const Layout layout = Layout::FromSize(size.width, size.height);
        const Palette palette = PaletteFor(theme_);
        renderTarget_->Clear(palette.background);

        DrawMetadata(layout, palette);
        DrawSpectrum(layout, palette);
        DrawProgress(layout, palette);
        DrawControls(layout, palette);
        DrawPlaylist(layout, palette);

        const HRESULT result = renderTarget_->EndDraw();
        if (result == D2DERR_RECREATE_TARGET) {
            DiscardDeviceResources();
            InvalidateRect(window_, nullptr, FALSE);
        }
    }

    void DrawSpectrum(const Layout& layout, const Palette& palette) {
        DrawDottedGrid(
            D2D1::RectF(0.0f, 0.0f, layout.width, layout.height),
            13.0f,
            palette.outerGrid,
            1.0f);

        // The graph is intentionally unboxed: only the page-wide dot grid
        // remains, with no panel fill, inner frame or perimeter border.
        const float innerLeft = layout.panel.left + 10.0f;
        const float innerRight = layout.panel.right - 10.0f;
        const float innerTop = layout.panel.top + 14.0f;
        const float innerBottom = layout.panel.bottom - 2.0f;
        const float areaWidth = innerRight - innerLeft;
        const float areaHeight = innerBottom - innerTop;
        const float pitch = areaWidth / cryo::kAnalysisBands;
        const float shadowMaxHeight = areaHeight * 0.17f;
        const float transientMaxHeight = areaHeight * 0.48f;
        const float shadowColumnWidth =
            std::clamp(pitch * 0.48f, 2.4f, 3.5f);
        std::array<D2D1_POINT_2F, cryo::kAnalysisBands> envelope{};

        // Two independent series share the same bottom baseline. Gray columns
        // represent spectrum strength (and vary in brightness with loudness).
        // Thin white/black transient lines rise independently from the bottom;
        // they are overlaid, never attached to or stacked on the column tops.
        for (int index = 0; index < cryo::kAnalysisBands; ++index) {
            const size_t position = static_cast<size_t>(index);
            const float strength = std::clamp(smoothedBands_[position], 0.0f, 1.0f);
            const float transient =
                std::clamp(transientBands_[position], 0.0f, 1.0f);
            const float xCenter = innerLeft + (static_cast<float>(index) + 0.5f) * pitch;
            const float shadowHeight =
                1.8f + std::pow(strength, 1.04f) * shadowMaxHeight;
            const float shadowTop = innerBottom - shadowHeight;
            const float transientHeight =
                std::pow(transient, 0.92f) * transientMaxHeight;
            const float top = innerBottom - transientHeight;
            envelope[position] = D2D1::Point2F(xCenter, top);

            const float loudness = std::pow(
                std::clamp(loudnessBands_[position], 0.0f, 1.0f),
                1.24f);
            // Horizontal-only feather; no vertical fade.
            SetColor(palette.spectrumFill, 0.015f + loudness * 0.12f);
            renderTarget_->FillRectangle(
                D2D1::RectF(
                    xCenter - shadowColumnWidth * 0.82f,
                    shadowTop,
                    xCenter + shadowColumnWidth * 0.82f,
                    innerBottom),
                brush_);
            const D2D1_RECT_F shadowRect = D2D1::RectF(
                xCenter - shadowColumnWidth * 0.5f,
                shadowTop,
                xCenter + shadowColumnWidth * 0.5f,
                innerBottom);
            // Column brightness follows band loudness from very dark gray to
            // light gray. Keeping it just below white preserves contrast for
            // the pure white/black transient line overlaid on top.
            SetColor(palette.spectrumFill, 0.10f + loudness * 0.82f);
            const float radius =
                std::min(1.1f, shadowColumnWidth * 0.28f);
            renderTarget_->FillRoundedRectangle(
                D2D1::RoundedRect(shadowRect, radius, radius),
                brush_);
        }

        // Onset glow: wide, soft passes are drawn behind the crisp transient
        // trace. Both the halo width and its opacity rise with onset strength.
        for (int index = 0; index < cryo::kAnalysisBands; ++index) {
            const size_t position = static_cast<size_t>(index);
            const float transient =
                std::clamp(transientBands_[position], 0.0f, 1.0f);
            if (transient <= 0.006f) {
                continue;
            }
            const float xCenter =
                innerLeft + (static_cast<float>(index) + 0.5f) * pitch;
            const float top = envelope[position].y;
            const float outerGlow = std::pow(transient, 1.70f);
            const float innerGlow = std::pow(transient, 1.35f);
            const float outerHalfWidth = 2.6f + outerGlow * 3.8f;
            const float innerHalfWidth = 1.4f + innerGlow * 2.1f;
            SetColor(palette.icon, 0.018f + outerGlow * 0.145f);
            renderTarget_->FillRectangle(
                D2D1::RectF(
                    xCenter - outerHalfWidth,
                    top,
                    xCenter + outerHalfWidth,
                    innerBottom),
                brush_);
            SetColor(palette.icon, 0.035f + innerGlow * 0.22f);
            renderTarget_->FillRectangle(
                D2D1::RectF(
                    xCenter - innerHalfWidth,
                    top,
                    xCenter + innerHalfWidth,
                    innerBottom),
                brush_);
        }

        // A separate glow pass follows the polyline connecting active onset
        // bands. Segment intensity uses the stronger endpoint so peaks bloom
        // more than neighbouring low-energy transient segments.
        for (int index = 1; index < cryo::kAnalysisBands; ++index) {
            const float before =
                std::clamp(transientBands_[static_cast<size_t>(index - 1)], 0.0f, 1.0f);
            const float after =
                std::clamp(transientBands_[static_cast<size_t>(index)], 0.0f, 1.0f);
            const float transient = std::max(before, after);
            if (transient <= 0.006f) {
                continue;
            }
            const float outerGlow = std::pow(transient, 1.55f);
            const float innerGlow = std::pow(transient, 1.25f);
            SetColor(palette.icon, 0.02f + outerGlow * 0.135f);
            renderTarget_->DrawLine(
                envelope[static_cast<size_t>(index - 1)],
                envelope[static_cast<size_t>(index)],
                brush_,
                5.0f + outerGlow * 6.0f);
            SetColor(palette.icon, 0.04f + innerGlow * 0.19f);
            renderTarget_->DrawLine(
                envelope[static_cast<size_t>(index - 1)],
                envelope[static_cast<size_t>(index)],
                brush_,
                2.6f + innerGlow * 3.4f);
        }

        // Crisp vertical transient lines sit above the soft glow layers.
        for (int index = 0; index < cryo::kAnalysisBands; ++index) {
            const size_t position = static_cast<size_t>(index);
            const float strength =
                std::clamp(smoothedBands_[position], 0.0f, 1.0f);
            const float transient =
                std::clamp(transientBands_[position], 0.0f, 1.0f);
            if (transient > 0.006f) {
                const float xCenter =
                    innerLeft + (static_cast<float>(index) + 0.5f) * pitch;
                const float top = envelope[position].y;
                const float brightness =
                    std::clamp(0.66f * strength + 0.34f * transient, 0.0f, 1.0f);
                SetColor(palette.icon, 0.24f + brightness * 0.76f);
                renderTarget_->FillRectangle(
                    D2D1::RectF(
                        xCenter - 0.55f,
                        top,
                        xCenter + 0.55f,
                        innerBottom),
                    brush_);
            }
        }

        // Connect only bands that currently contain a transient line.
        SetColor(palette.icon, 0.76f);
        for (int index = 1; index < cryo::kAnalysisBands; ++index) {
            if (transientBands_[static_cast<size_t>(index - 1)] <= 0.006f &&
                transientBands_[static_cast<size_t>(index)] <= 0.006f) {
                continue;
            }
            renderTarget_->DrawLine(
                envelope[static_cast<size_t>(index - 1)],
                envelope[static_cast<size_t>(index)],
                brush_,
                1.0f);
        }

        // Only local onset peaks receive a small circular node.
        for (int index = 1; index < cryo::kAnalysisBands - 1; ++index) {
            const float transient = transientBands_[static_cast<size_t>(index)];
            const float before = transientBands_[static_cast<size_t>(index - 1)];
            const float after = transientBands_[static_cast<size_t>(index + 1)];
            if (transient <= 0.055f || transient < before ||
                transient <= after) {
                continue;
            }
            const float glow = std::pow(
                std::clamp(transient, 0.0f, 1.0f),
                1.35f);
            SetColor(palette.icon, 0.025f + glow * 0.15f);
            renderTarget_->FillEllipse(
                D2D1::Ellipse(
                    envelope[static_cast<size_t>(index)],
                    4.4f + glow * 5.6f,
                    4.4f + glow * 5.6f),
                brush_);
            SetColor(palette.icon, 0.05f + glow * 0.24f);
            renderTarget_->FillEllipse(
                D2D1::Ellipse(
                    envelope[static_cast<size_t>(index)],
                    3.0f + glow * 3.1f,
                    3.0f + glow * 3.1f),
                brush_);
            SetColor(palette.icon, 0.55f + transient * 0.45f);
            renderTarget_->FillEllipse(
                D2D1::Ellipse(envelope[static_cast<size_t>(index)], 2.25f, 2.25f),
                brush_);
        }

        // The oscilloscope trace stays in the open upper band, separate from
        // the bright spectrum columns below.
        const float waveCenterY = innerTop + areaHeight * 0.14f;
        const float waveHalfHeight = areaHeight * 0.115f;
        for (int pass = 0; pass < 2; ++pass) {
            SetColor(
                pass == 0 ? palette.waveform : palette.waveformCore,
                pass == 0 ? 0.78f : 0.98f);
            const float width = pass == 0 ? 3.0f : 1.35f;
            D2D1_POINT_2F previous{};
            for (int index = 0; index < cryo::kWaveformPoints; ++index) {
                const float x =
                    innerLeft +
                    areaWidth * static_cast<float>(index) /
                        static_cast<float>(cryo::kWaveformPoints - 1);
                const float displayValue = std::clamp(
                    smoothedWaveform_[static_cast<size_t>(index)] * 1.9f,
                    -1.0f,
                    1.0f);
                const float y =
                    waveCenterY -
                    displayValue * waveHalfHeight;
                const D2D1_POINT_2F point = D2D1::Point2F(x, y);
                if (index > 0) {
                    renderTarget_->DrawLine(previous, point, brush_, width);
                }
                previous = point;
            }
        }

        const auto snapshot = player_.Snapshot();
        const float indicatorX = layout.panel.right - 22.0f;
        const float indicatorY = layout.panel.top + 9.0f;
        SetColor(palette.warm, snapshot.hasFile ? 0.92f : 0.28f);
        renderTarget_->FillRectangle(
            D2D1::RectF(indicatorX, indicatorY, indicatorX + 3.0f, indicatorY + 5.0f),
            brush_);
        SetColor(
            snapshot.state == cryo::PlaybackState::Error
                ? palette.error
                : palette.spectrumOutline,
            snapshot.hasFile ? 1.0f : 0.28f);
        renderTarget_->FillRectangle(
            D2D1::RectF(
                indicatorX + 5.0f,
                indicatorY,
                indicatorX + 8.0f,
                indicatorY + 5.0f),
            brush_);
        SetColor(
            snapshot.state == cryo::PlaybackState::Playing
                ? palette.waveformCore
                : palette.panelInnerStroke,
            snapshot.hasFile ? 1.0f : 0.28f);
        renderTarget_->FillRectangle(
            D2D1::RectF(
                indicatorX + 10.0f,
                indicatorY,
                indicatorX + 13.0f,
                indicatorY + 5.0f),
            brush_);
    }

    void DrawDottedGrid(
        const D2D1_RECT_F& bounds,
        float spacing,
        const D2D1_COLOR_F& color,
        float width) {
        if (dottedStroke_ == nullptr) {
            return;
        }
        SetColor(color);
        for (float y = bounds.top + spacing; y < bounds.bottom; y += spacing) {
            renderTarget_->DrawLine(
                D2D1::Point2F(bounds.left, y),
                D2D1::Point2F(bounds.right, y),
                brush_,
                width,
                dottedStroke_);
        }
        for (float x = bounds.left + spacing; x < bounds.right; x += spacing) {
            renderTarget_->DrawLine(
                D2D1::Point2F(x, bounds.top),
                D2D1::Point2F(x, bounds.bottom),
                brush_,
                width,
                dottedStroke_);
        }
    }

    void DrawProgress(const Layout& layout, const Palette& palette) {
        const float left = layout.panel.left + 10.0f;
        const float right = layout.panel.right - 10.0f;
        const float y = layout.progressY;
        const float halfHeight = 1.25f;

        // Classic compact-player seek bar: one continuous groove, a filled
        // played segment, and a small beveled thumb. No ticks or ornament.
        SetColor(palette.track);
        renderTarget_->FillRectangle(
            D2D1::RectF(
                left,
                y - halfHeight,
                right,
                y + halfHeight),
            brush_);
        SetColor(palette.panelInnerStroke, 0.86f);
        renderTarget_->DrawRectangle(
            D2D1::RectF(
                left,
                y - halfHeight,
                right,
                y + halfHeight),
            brush_,
            0.75f);

        const auto snapshot = player_.Snapshot();
        double fraction = 0.0;
        if (draggingProgress_) {
            fraction = previewProgress_;
        } else if (snapshot.durationSeconds > 0.0) {
            fraction = std::clamp(
                snapshot.positionSeconds / snapshot.durationSeconds, 0.0, 1.0);
        }

        const float activeRight =
            left + (right - left) * static_cast<float>(fraction);
        const bool nearProgress =
            hot_ == Hit::Progress || draggingProgress_;
        if (snapshot.hasFile) {
            SetColor(palette.icon);
            renderTarget_->FillRectangle(
                D2D1::RectF(
                    left,
                    y - halfHeight,
                    activeRight,
                    y + halfHeight),
                brush_);

            const float radius = nearProgress ? 5.0f : 4.0f;
            SetColor(palette.panel);
            renderTarget_->FillEllipse(
                D2D1::Ellipse(
                    D2D1::Point2F(activeRight, y),
                    radius + 1.15f,
                    radius + 1.15f),
                brush_);
            SetColor(palette.icon);
            renderTarget_->FillEllipse(
                D2D1::Ellipse(
                    D2D1::Point2F(activeRight, y),
                    radius,
                    radius),
                brush_);
            SetColor(palette.panel, 0.72f);
            renderTarget_->FillRectangle(
                D2D1::RectF(
                    activeRight - 1.0f,
                    y - radius + 1.7f,
                    activeRight + 1.0f,
                    y - radius + 2.7f),
                brush_);
        }
    }

    void DrawControls(const Layout& layout, const Palette& palette) {
        const auto snapshot = player_.Snapshot();
        const bool hasFile = snapshot.hasFile;
        const bool playing = snapshot.state == cryo::PlaybackState::Playing;

        DrawHover(layout.play, palette, hot_ == Hit::PlayPause);
        DrawHover(layout.stop, palette, hot_ == Hit::Stop);
        DrawHover(layout.playlist, palette, hot_ == Hit::Playlist);
        DrawHover(layout.previous, palette, hot_ == Hit::Previous);
        DrawHover(layout.next, palette, hot_ == Hit::Next);
        DrawHover(layout.shuffle, palette, hot_ == Hit::Shuffle);
        DrawHover(layout.repeat, palette, hot_ == Hit::Repeat);
        DrawHover(layout.systemListen, palette, hot_ == Hit::SystemListen);
        DrawHover(layout.volume, palette, hot_ == Hit::Volume);
        DrawHover(layout.theme, palette, hot_ == Hit::Theme);

        const float centerY = layout.controlY;
        const float regionWidth = layout.panel.right - layout.panel.left;
        const float cluster =
            layout.panel.left +
            regionWidth * (regionWidth < 420.0f ? 0.32f : 0.42f);

        // Queue/list: three compact lines with round bullets. No text label
        // and no rectangular button backing.
        const float playlistX =
            (layout.playlist.left + layout.playlist.right) * 0.5f;
        const bool playlistAvailable = hasFile && !snapshot.systemListening;
        SetColor(
            playlistOpen_ || playlistAvailable
                ? palette.icon
                : palette.iconMuted,
            playlistOpen_ || hot_ == Hit::Playlist || playlistAvailable
                ? 1.0f
                : 0.55f);
        for (int row = -1; row <= 1; ++row) {
            const float lineY =
                centerY + static_cast<float>(row) * 5.0f;
            renderTarget_->FillEllipse(
                D2D1::Ellipse(
                    D2D1::Point2F(playlistX - 8.0f, lineY),
                    1.25f,
                    1.25f),
                brush_);
            renderTarget_->DrawLine(
                D2D1::Point2F(playlistX - 3.5f, lineY),
                D2D1::Point2F(playlistX + 8.0f, lineY),
                brush_,
                1.45f,
                roundStroke_);
        }
        if (playlistOpen_) {
            renderTarget_->FillEllipse(
                D2D1::Ellipse(
                    D2D1::Point2F(playlistX, centerY + 11.0f),
                    1.7f,
                    1.7f),
                brush_);
        }

        // Stop: a softly rounded glyph, with no button container behind it.
        SetColor(hasFile ? palette.icon : palette.iconMuted, hasFile ? 1.0f : 0.55f);
        renderTarget_->FillRoundedRectangle(
            D2D1::RoundedRect(
                D2D1::RectF(
                    cluster - 74.0f,
                    centerY - 6.5f,
                    cluster - 61.0f,
                    centerY + 6.5f),
                3.4f,
                3.4f),
            brush_);

        // Previous: flat bar plus a mirrored triangle.
        SetColor(hasFile ? palette.icon : palette.iconMuted, hasFile ? 1.0f : 0.55f);
        DrawGeometryAt(previousGeometry_, cluster - 30.0f, centerY, 15.0f, -1.0f);
        renderTarget_->FillRoundedRectangle(
            D2D1::RoundedRect(
                D2D1::RectF(
                    cluster - 42.0f,
                    centerY - 8.0f,
                    cluster - 39.0f,
                    centerY + 8.0f),
                1.5f,
                1.5f),
            brush_);

        // Conventional transport glyph: no permanent colored key behind it.
        SetColor(
            hasFile ? palette.icon : palette.iconMuted,
            hasFile ? 1.0f : 0.55f);
        if (playing) {
            renderTarget_->FillRoundedRectangle(
                D2D1::RoundedRect(
                    D2D1::RectF(
                        cluster - 7.5f,
                        centerY - 9.5f,
                        cluster - 2.5f,
                        centerY + 9.5f),
                    2.5f,
                    2.5f),
                brush_);
            renderTarget_->FillRoundedRectangle(
                D2D1::RoundedRect(
                    D2D1::RectF(
                        cluster + 2.5f,
                        centerY - 9.5f,
                        cluster + 7.5f,
                        centerY + 9.5f),
                    2.5f,
                    2.5f),
                brush_);
        } else {
            DrawGeometryAt(playGeometry_, cluster + 1.0f, centerY, 18.0f, 1.0f);
        }

        // Next.
        SetColor(hasFile ? palette.icon : palette.iconMuted, hasFile ? 1.0f : 0.55f);
        DrawGeometryAt(nextGeometry_, cluster + 30.0f, centerY, 16.0f, 1.0f);
        renderTarget_->FillRoundedRectangle(
            D2D1::RoundedRect(
                D2D1::RectF(
                    cluster + 39.0f,
                    centerY - 8.0f,
                    cluster + 42.0f,
                    centerY + 8.0f),
                1.5f,
                1.5f),
            brush_);

        // Shuffle: two crossing arrows; an underline marks the enabled state.
        const float shuffleX =
            (layout.shuffle.left + layout.shuffle.right) * 0.5f;
        SetColor(shuffleEnabled_ ? palette.icon : palette.iconMuted);
        DrawStrokedGeometryAt(
            shuffleGeometry_, shuffleX, centerY, 10.0f, 1.65f);
        DrawGeometryAt(
            playGeometry_, shuffleX + 6.0f, centerY - 5.0f, 5.2f, 1.0f);
        DrawGeometryAt(
            playGeometry_, shuffleX + 6.0f, centerY + 5.0f, 5.2f, 1.0f);
        if (shuffleEnabled_) {
            renderTarget_->FillEllipse(
                D2D1::Ellipse(
                    D2D1::Point2F(shuffleX, centerY + 11.0f),
                    1.7f,
                    1.7f),
                brush_);
        }

        // Repeat cycles through off, repeat-all and repeat-one.
        const float repeatX =
            (layout.repeat.left + layout.repeat.right) * 0.5f;
        const bool repeatActive = repeatMode_ != RepeatMode::Off;
        SetColor(repeatActive ? palette.icon : palette.iconMuted);
        DrawStrokedGeometryAt(
            repeatGeometry_, repeatX, centerY, 10.0f, 1.65f);
        DrawGeometryAt(
            playGeometry_, repeatX + 6.0f, centerY - 3.4f, 5.2f, 1.0f);
        DrawGeometryAt(
            playGeometry_, repeatX - 6.0f, centerY + 3.4f, 5.2f, -1.0f);
        if (repeatMode_ == RepeatMode::One) {
            renderTarget_->DrawLine(
                D2D1::Point2F(repeatX, centerY - 3.0f),
                D2D1::Point2F(repeatX, centerY + 2.8f),
                brush_,
                1.35f,
                roundStroke_);
            renderTarget_->DrawLine(
                D2D1::Point2F(repeatX - 2.0f, centerY - 1.0f),
                D2D1::Point2F(repeatX, centerY - 3.0f),
                brush_,
                1.35f,
                roundStroke_);
        }

        // System-audio loopback: a circular monitor mark with three live bars.
        const float listenX =
            (layout.systemListen.left + layout.systemListen.right) * 0.5f;
        const bool systemActive = snapshot.systemListening;
        if (systemActive) {
            SetColor(palette.icon);
            renderTarget_->FillEllipse(
                D2D1::Ellipse(D2D1::Point2F(listenX, centerY), 8.5f, 8.5f),
                brush_);
            SetColor(palette.background);
        } else {
            SetColor(palette.iconMuted);
            renderTarget_->DrawEllipse(
                D2D1::Ellipse(D2D1::Point2F(listenX, centerY), 8.0f, 8.0f),
                brush_,
                1.25f);
        }
        const std::array<float, 3> monitorHeights = {5.0f, 10.0f, 7.0f};
        for (int index = 0; index < 3; ++index) {
            const float barX =
                listenX + (static_cast<float>(index) - 1.0f) * 3.0f;
            const float halfHeight =
                monitorHeights[static_cast<size_t>(index)] * 0.5f;
            renderTarget_->FillRoundedRectangle(
                D2D1::RoundedRect(
                    D2D1::RectF(
                        barX - 0.75f,
                        centerY - halfHeight,
                        barX + 0.75f,
                        centerY + halfHeight),
                    0.75f,
                    0.75f),
                brush_);
        }

        const float volumeIconX = layout.volume.left + 16.0f;
        SetColor(muted_ ? palette.iconMuted : palette.icon);
        DrawStrokedGeometryAt(
            speakerGeometry_, volumeIconX, centerY, 17.0f, 1.55f);
        if (muted_) {
            renderTarget_->DrawLine(
                D2D1::Point2F(volumeIconX + 7.0f, centerY - 4.0f),
                D2D1::Point2F(volumeIconX + 14.0f, centerY + 4.0f),
                brush_,
                1.7f,
                roundStroke_);
            renderTarget_->DrawLine(
                D2D1::Point2F(volumeIconX + 14.0f, centerY - 4.0f),
                D2D1::Point2F(volumeIconX + 7.0f, centerY + 4.0f),
                brush_,
                1.7f,
                roundStroke_);
        }

        const float volumeLeft = layout.volumeBar.left;
        const float volumeRight = layout.volumeBar.right;
        SetColor(palette.track);
        renderTarget_->FillRoundedRectangle(
            D2D1::RoundedRect(
                D2D1::RectF(
                    volumeLeft,
                    centerY - 2.0f,
                    volumeRight,
                    centerY + 2.0f),
                2.0f,
                2.0f),
            brush_);
        for (int tick = 1; tick < 4; ++tick) {
            const float tickX =
                volumeLeft + (volumeRight - volumeLeft) * static_cast<float>(tick) / 4.0f;
            SetColor(palette.panelInnerStroke);
            renderTarget_->DrawLine(
                D2D1::Point2F(tickX, centerY - 5.5f),
                D2D1::Point2F(tickX, centerY + 5.5f),
                brush_,
                0.8f,
                roundStroke_);
        }
        const float volumeFraction = muted_ ? 0.0f : volume_;
        const float volumeX =
            volumeLeft + (volumeRight - volumeLeft) * volumeFraction;
        SetColor(palette.spectrumOutline);
        renderTarget_->FillRoundedRectangle(
            D2D1::RoundedRect(
                D2D1::RectF(
                    volumeLeft,
                    centerY - 2.0f,
                    volumeX,
                    centerY + 2.0f),
                2.0f,
                2.0f),
            brush_);
        SetColor(palette.spectrumBright, 0.9f);
        renderTarget_->FillRoundedRectangle(
            D2D1::RoundedRect(
                D2D1::RectF(
                    volumeLeft,
                    centerY - 2.0f,
                    volumeX,
                    centerY - 0.8f),
                0.6f,
                0.6f),
            brush_);
        if (hot_ == Hit::VolumeBar || draggingVolume_) {
            SetColor(palette.warm);
            renderTarget_->FillEllipse(
                D2D1::Ellipse(
                    D2D1::Point2F(volumeX, centerY),
                    3.6f,
                    3.6f),
                brush_);
        }

        // Smooth circular half-tone emblem instead of a square palette tile.
        const float swatchX = layout.theme.left + 17.0f;
        const float swatchY = centerY;
        SetColor(hot_ == Hit::Theme ? palette.warm : palette.icon);
        renderTarget_->DrawEllipse(
            D2D1::Ellipse(
                D2D1::Point2F(swatchX, swatchY),
                8.0f,
                8.0f),
            brush_,
            1.15f);
        SetColor(hot_ == Hit::Theme ? palette.warm : palette.icon);
        DrawGeometryAt(themeGeometry_, swatchX, swatchY, 6.2f, 1.0f);
    }

    D2D1_RECT_F PlaylistPanelRect(const Layout& layout) const {
        const int rows = std::clamp(
            static_cast<int>(playlist_.size()), 1, kPlaylistVisibleRows);
        const float height =
            static_cast<float>(rows) * kPlaylistRowHeight +
            kPlaylistPadding * 2.0f;
        const float width = std::min(
            330.0f,
            layout.panel.right - layout.panel.left - 12.0f);
        return D2D1::RectF(
            layout.panel.left + 6.0f,
            layout.panel.bottom - height,
            layout.panel.left + 6.0f + width,
            layout.panel.bottom);
    }

    int PlaylistRowAt(
        const Layout& layout,
        float x,
        float y) const {
        if (!playlistOpen_ || playlist_.empty()) {
            return -1;
        }
        const D2D1_RECT_F panel = PlaylistPanelRect(layout);
        if (!Contains(panel, x, y)) {
            return -1;
        }
        const float relativeY = y - panel.top - kPlaylistPadding;
        if (relativeY < 0.0f) {
            return -1;
        }
        const int visibleRow =
            static_cast<int>(std::floor(relativeY / kPlaylistRowHeight));
        if (visibleRow < 0 || visibleRow >= kPlaylistVisibleRows) {
            return -1;
        }
        const int index = playlistScroll_ + visibleRow;
        return index >= 0 && index < static_cast<int>(playlist_.size())
            ? index
            : -1;
    }

    void DrawPlaylist(const Layout& layout, const Palette& palette) {
        if (!playlistOpen_ || playlist_.empty()) {
            return;
        }
        const D2D1_RECT_F panel = PlaylistPanelRect(layout);
        SetColor(palette.panel, 0.98f);
        renderTarget_->FillRoundedRectangle(
            D2D1::RoundedRect(panel, 7.0f, 7.0f),
            brush_);
        SetColor(palette.panelStroke, 0.78f);
        renderTarget_->DrawRoundedRectangle(
            D2D1::RoundedRect(panel, 7.0f, 7.0f),
            brush_,
            0.8f);

        const D2D1_RECT_F clip = D2D1::RectF(
            panel.left + kPlaylistPadding,
            panel.top + kPlaylistPadding,
            panel.right - kPlaylistPadding,
            panel.bottom - kPlaylistPadding);
        renderTarget_->PushAxisAlignedClip(
            clip, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        const int first = std::clamp(
            playlistScroll_,
            0,
            std::max(0, static_cast<int>(playlist_.size()) - 1));
        const int last = std::min(
            static_cast<int>(playlist_.size()),
            first + kPlaylistVisibleRows);
        for (int index = first; index < last; ++index) {
            const float top =
                panel.top + kPlaylistPadding +
                static_cast<float>(index - first) * kPlaylistRowHeight;
            const D2D1_RECT_F row = D2D1::RectF(
                panel.left + kPlaylistPadding,
                top,
                panel.right - kPlaylistPadding,
                top + kPlaylistRowHeight - 1.0f);
            const bool current = index == playlistIndex_;
            const bool hovered = index == playlistHoverIndex_;
            if (current || hovered) {
                SetColor(palette.hover, current ? 0.96f : 0.62f);
                renderTarget_->FillRoundedRectangle(
                    D2D1::RoundedRect(row, 4.0f, 4.0f),
                    brush_);
            }
            if (current) {
                SetColor(palette.icon);
                renderTarget_->FillEllipse(
                    D2D1::Ellipse(
                        D2D1::Point2F(row.left + 9.0f, (row.top + row.bottom) * 0.5f),
                        2.15f,
                        2.15f),
                    brush_);
            }
            const std::wstring name =
                playlist_[static_cast<size_t>(index)].stem().wstring();
            if (playlistFormat_ != nullptr && !name.empty()) {
                SetColor(palette.icon, current ? 1.0f : 0.80f);
                renderTarget_->DrawText(
                    name.c_str(),
                    static_cast<UINT32>(name.size()),
                    playlistFormat_,
                    D2D1::RectF(
                        row.left + (current ? 19.0f : 10.0f),
                        row.top + 1.0f,
                        row.right - 8.0f,
                        row.bottom),
                    brush_,
                    D2D1_DRAW_TEXT_OPTIONS_CLIP,
                    DWRITE_MEASURING_MODE_NATURAL);
            }
        }
        renderTarget_->PopAxisAlignedClip();
    }

    void DrawHover(
        const D2D1_RECT_F& rectangle,
        const Palette& palette,
        bool hovered) {
        if (!hovered) {
            return;
        }
        SetColor(palette.hover);
        const float radius =
            std::min(
                RectWidth(rectangle),
                rectangle.bottom - rectangle.top) *
            0.47f;
        renderTarget_->FillEllipse(
            D2D1::Ellipse(
                D2D1::Point2F(
                    (rectangle.left + rectangle.right) * 0.5f,
                    (rectangle.top + rectangle.bottom) * 0.5f),
                radius,
                radius),
            brush_);
    }

    void DrawGeometryAt(
        ID2D1PathGeometry* geometry,
        float x,
        float y,
        float radius,
        float mirror) {
        if (geometry == nullptr) {
            return;
        }
        const D2D1_MATRIX_3X2_F transform =
            D2D1::Matrix3x2F::Scale(mirror * radius, radius) *
            D2D1::Matrix3x2F::Translation(x, y);
        renderTarget_->SetTransform(transform);
        renderTarget_->FillGeometry(geometry, brush_);
        renderTarget_->SetTransform(D2D1::Matrix3x2F::Identity());
    }

    void DrawStrokedGeometryAt(
        ID2D1PathGeometry* geometry,
        float x,
        float y,
        float radius,
        float width) {
        if (geometry == nullptr || roundStroke_ == nullptr) {
            return;
        }
        const D2D1_MATRIX_3X2_F transform =
            D2D1::Matrix3x2F::Scale(radius, radius) *
            D2D1::Matrix3x2F::Translation(x, y);
        renderTarget_->SetTransform(transform);
        renderTarget_->DrawGeometry(
            geometry,
            brush_,
            width / std::max(1.0f, radius),
            roundStroke_);
        renderTarget_->SetTransform(D2D1::Matrix3x2F::Identity());
    }

    void SetColor(const D2D1_COLOR_F& color, float alphaMultiplier = 1.0f) {
        if (brush_ == nullptr) {
            return;
        }
        D2D1_COLOR_F adjusted = color;
        adjusted.a *= alphaMultiplier;
        brush_->SetColor(adjusted);
    }

    float ToDipX(int pixelX) const {
        const UINT dpi = GetDpiForWindow(window_);
        return static_cast<float>(pixelX) * 96.0f / static_cast<float>(dpi);
    }

    float ToDipY(int pixelY) const {
        const UINT dpi = GetDpiForWindow(window_);
        return static_cast<float>(pixelY) * 96.0f / static_cast<float>(dpi);
    }

    Layout CurrentLayout() const {
        const UINT dpi = GetDpiForWindow(window_);
        RECT client{};
        GetClientRect(window_, &client);
        return Layout::FromSize(
            static_cast<float>(client.right - client.left) * 96.0f /
                static_cast<float>(dpi),
            static_cast<float>(client.bottom - client.top) * 96.0f /
                static_cast<float>(dpi));
    }

    Hit HitTest(float x, float y) const {
        const Layout layout = CurrentLayout();
        if (PlaylistRowAt(layout, x, y) >= 0) {
            return Hit::PlaylistRow;
        }
        if (Contains(layout.play, x, y)) {
            return Hit::PlayPause;
        }
        if (Contains(layout.stop, x, y)) {
            return Hit::Stop;
        }
        if (Contains(layout.playlist, x, y)) {
            return Hit::Playlist;
        }
        if (Contains(layout.previous, x, y)) {
            return Hit::Previous;
        }
        if (Contains(layout.next, x, y)) {
            return Hit::Next;
        }
        if (Contains(layout.shuffle, x, y)) {
            return Hit::Shuffle;
        }
        if (Contains(layout.repeat, x, y)) {
            return Hit::Repeat;
        }
        if (Contains(layout.systemListen, x, y)) {
            return Hit::SystemListen;
        }
        if (Contains(layout.theme, x, y)) {
            return Hit::Theme;
        }
        if (Contains(layout.volume, x, y)) {
            return Hit::Volume;
        }
        if (Contains(layout.volumeBar, x, y)) {
            return Hit::VolumeBar;
        }
        if (Contains(layout.progress, x, y)) {
            return Hit::Progress;
        }
        return Hit::None;
    }

    void TrackMouseEventOnce() {
        if (trackingMouse_) {
            return;
        }
        TRACKMOUSEEVENT event{};
        event.cbSize = sizeof(event);
        event.dwFlags = TME_LEAVE;
        event.hwndTrack = window_;
        if (TrackMouseEvent(&event)) {
            trackingMouse_ = true;
        }
    }

    void BeginPointerAction(float x, float y) {
        const Hit hit = HitTest(x, y);
        hot_ = hit;
        const auto snapshot = player_.Snapshot();
        const Layout layout = CurrentLayout();
        const int playlistRow = PlaylistRowAt(layout, x, y);
        if (playlistRow >= 0) {
            OpenPlaylistIndex(playlistRow, true);
            InvalidateRect(window_, nullptr, FALSE);
            return;
        }
        if (playlistOpen_ && Contains(PlaylistPanelRect(layout), x, y)) {
            return;
        }
        if (playlistOpen_ && hit != Hit::Playlist) {
            playlistOpen_ = false;
            playlistHoverIndex_ = -1;
            InvalidateRect(window_, nullptr, FALSE);
            return;
        }
        if (snapshot.systemListening &&
            hit != Hit::SystemListen && hit != Hit::Theme) {
            return;
        }
        switch (hit) {
        case Hit::PlayPause:
            player_.TogglePlayPause();
            break;
        case Hit::Stop:
            player_.Stop();
            ResetVisualization();
            break;
        case Hit::Previous:
            OpenRelative(-1, snapshot.positionSeconds > 3.0);
            break;
        case Hit::Next:
            OpenRelative(1, false);
            break;
        case Hit::Shuffle:
            ToggleShuffle();
            break;
        case Hit::Repeat:
            CycleRepeatMode();
            break;
        case Hit::Playlist:
            TogglePlaylistPanel();
            break;
        case Hit::SystemListen:
            ToggleSystemListenMode();
            break;
        case Hit::Theme:
            theme_ = 1 - theme_;
            ApplyTitleBarTheme();
            SaveSettings();
            break;
        case Hit::Volume:
            ToggleMute();
            break;
        case Hit::VolumeBar:
            draggingVolume_ = true;
            SetCapture(window_);
            UpdateVolumeDrag(x);
            break;
        case Hit::Progress:
            if (snapshot.hasFile && snapshot.durationSeconds > 0.0) {
                draggingProgress_ = true;
                SetCapture(window_);
                UpdateProgressDrag(x);
            }
            break;
        default:
            break;
        }
        InvalidateRect(window_, nullptr, FALSE);
    }

    void EndPointerAction(float x, float y) {
        if (draggingProgress_) {
            UpdateProgressDrag(x);
            const auto snapshot = player_.Snapshot();
            const double target =
                previewProgress_ * std::max(0.0, snapshot.durationSeconds);
            draggingProgress_ = false;
            if (GetCapture() == window_) {
                ReleaseCapture();
            }
            ResetVisualization();
            player_.Seek(target);
        } else if (draggingVolume_) {
            UpdateVolumeDrag(x);
            draggingVolume_ = false;
            if (GetCapture() == window_) {
                ReleaseCapture();
            }
            SaveSettings();
        } else {
            hot_ = HitTest(x, y);
        }
        InvalidateRect(window_, nullptr, FALSE);
    }

    void UpdateProgressDrag(float x) {
        const Layout layout = CurrentLayout();
        const float left = layout.panel.left + 10.0f;
        const float right = layout.panel.right - 10.0f;
        previewProgress_ =
            std::clamp((x - left) / std::max(1.0f, right - left), 0.0f, 1.0f);
        InvalidateRect(window_, nullptr, FALSE);
    }

    void UpdateVolumeDrag(float x) {
        const Layout layout = CurrentLayout();
        const float value = std::clamp(
            (x - layout.volumeBar.left) /
                std::max(1.0f, RectWidth(layout.volumeBar)),
            0.0f,
            1.0f);
        muted_ = value <= 0.001f;
        if (!muted_) {
            volume_ = value;
            previousVolume_ = value;
        }
        player_.SetVolume(muted_ ? 0.0f : volume_);
        InvalidateRect(window_, nullptr, FALSE);
    }

    void ToggleMute() {
        muted_ = !muted_;
        if (!muted_ && volume_ < 0.01f) {
            volume_ = std::max(previousVolume_, 0.35f);
        }
        player_.SetVolume(muted_ ? 0.0f : volume_);
        SaveSettings();
    }

    void HandleKeyDown(WPARAM key) {
        const auto snapshot = player_.Snapshot();
        const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        switch (key) {
        case VK_SPACE:
            player_.TogglePlayPause();
            break;
        case VK_LEFT:
            if (snapshot.hasFile) {
                ResetVisualization();
                player_.Seek(
                    snapshot.positionSeconds - (shift ? 30.0 : 5.0));
            }
            break;
        case VK_RIGHT:
            if (snapshot.hasFile) {
                ResetVisualization();
                player_.Seek(
                    snapshot.positionSeconds + (shift ? 30.0 : 5.0));
            }
            break;
        case VK_UP:
            muted_ = false;
            volume_ = std::min(1.0f, volume_ + 0.05f);
            previousVolume_ = volume_;
            player_.SetVolume(volume_);
            SaveSettings();
            break;
        case VK_DOWN:
            volume_ = std::max(0.0f, volume_ - 0.05f);
            muted_ = volume_ <= 0.001f;
            if (!muted_) {
                previousVolume_ = volume_;
            }
            player_.SetVolume(muted_ ? 0.0f : volume_);
            SaveSettings();
            break;
        case 'M':
            ToggleMute();
            break;
        case 'T':
            theme_ = 1 - theme_;
            ApplyTitleBarTheme();
            SaveSettings();
            break;
        case 'S':
            ToggleShuffle();
            break;
        case 'R':
            CycleRepeatMode();
            break;
        case 'P':
            TogglePlaylistPanel();
            break;
        case VK_ESCAPE:
            if (playlistOpen_) {
                playlistOpen_ = false;
                playlistHoverIndex_ = -1;
            }
            break;
        case 'L':
            ToggleSystemListenMode();
            break;
        case VK_HOME:
            if (snapshot.hasFile) {
                ResetVisualization();
                player_.Seek(0.0);
            }
            break;
        default:
            break;
        }
        InvalidateRect(window_, nullptr, FALSE);
    }

    void Tick() {
        const auto snapshot = player_.Snapshot();
        if (!metadataRequested_ && snapshot.hasFile &&
            snapshot.state != cryo::PlaybackState::Idle &&
            snapshot.state != cryo::PlaybackState::Loading) {
            LoadTrackMetadata();
        }
        const bool playing = snapshot.state == cryo::PlaybackState::Playing;
        if (playing) {
            const auto frame = player_.Visualization();
            for (int index = 0; index < cryo::kAnalysisBands; ++index) {
                const size_t position = static_cast<size_t>(index);
                const float incoming = frame.bands[position];
                const float current = smoothedBands_[position];
                const float nextBand =
                    incoming > current
                        ? current + (incoming - current) * 0.68f
                        : current + (incoming - current) * 0.18f;
                smoothedBands_[position] = nextBand;

                const float compressedEnergy = std::clamp(
                    std::log1p(frame.energyBands[position] * 5.0f) /
                        std::log1p(5.0f),
                    0.0f,
                    1.0f);
                loudnessBands_[position] +=
                    (compressedEnergy - loudnessBands_[position]) *
                    (compressedEnergy > loudnessBands_[position] ? 0.68f : 0.16f);
                const float fastPrevious = fastBands_[position];
                const float slowPrevious = slowBands_[position];
                fastBands_[position] =
                    fastPrevious +
                    (compressedEnergy - fastPrevious) *
                        (compressedEnergy > fastPrevious ? 0.72f : 0.18f);
                slowBands_[position] =
                    slowPrevious +
                    (compressedEnergy - slowPrevious) *
                        (compressedEnergy > slowPrevious ? 0.10f : 0.035f);
                const float centerFrequency =
                    32.0f *
                    std::pow(
                        18000.0f / 32.0f,
                        (static_cast<float>(index) + 0.5f) /
                            cryo::kAnalysisBands);
                const float positiveOnset = std::max(
                    0.0f,
                    fastBands_[position] - slowBands_[position]);
                const float onsetTarget = std::clamp(
                    positiveOnset * 6.5f *
                        DrumTransientGate(centerFrequency),
                    0.0f,
                    1.0f);
                transientBands_[position] +=
                    (onsetTarget - transientBands_[position]) *
                    (onsetTarget > transientBands_[position] ? 0.86f : 0.20f);

            }
            for (int index = 0; index < cryo::kWaveformPoints; ++index) {
                const size_t position = static_cast<size_t>(index);
                smoothedWaveform_[position] +=
                    (frame.waveform[position] - smoothedWaveform_[position]) * 0.58f;
            }
            InvalidateRect(window_, nullptr, FALSE);
        } else {
            const bool justEnded =
                snapshot.state == cryo::PlaybackState::Ended &&
                lastState_ != cryo::PlaybackState::Ended;
            if (snapshot.state != lastState_) {
                InvalidateRect(window_, nullptr, FALSE);
            }
            lastState_ = snapshot.state;
            if (justEnded && HandlePlaybackEnded()) {
                return;
            }
        }
        lastState_ = snapshot.state;
    }

    void ResetTrackMetadata() {
        trackInfo_ = {};
        metadataRequested_ = false;
        coverDirty_ = false;
        if (coverBitmap_ != nullptr) {
            coverBitmap_->Release();
            coverBitmap_ = nullptr;
        }
    }

    void LoadTrackMetadata() {
        metadataRequested_ = true;
        trackInfo_ = player_.Metadata();
        const std::filesystem::path current =
            NormalizePath(player_.CurrentPath());
        if (trackInfo_.title.empty()) {
            trackInfo_.title = current.stem().wstring();
        }
        if (trackInfo_.cover.empty()) {
            const std::filesystem::path folder = current.parent_path();
            const std::filesystem::path stem = current.stem();
            const std::vector<std::filesystem::path> candidates = {
                folder / L"cover.jpg",
                folder / L"cover.jpeg",
                folder / L"cover.png",
                folder / L"folder.jpg",
                folder / L"folder.png",
                folder / L"front.jpg",
                folder / (stem.wstring() + L".jpg"),
                folder / (stem.wstring() + L".png"),
            };
            for (const auto& candidate : candidates) {
                std::error_code error;
                if (!std::filesystem::is_regular_file(candidate, error) ||
                    error) {
                    continue;
                }
                trackInfo_.cover = ReadBinaryFile(candidate);
                if (!trackInfo_.cover.empty()) {
                    break;
                }
            }
        }
        coverDirty_ = true;
        InvalidateRect(window_, nullptr, FALSE);
    }

    void ResetVisualization() {
        smoothedBands_.fill(0.0f);
        loudnessBands_.fill(0.0f);
        fastBands_.fill(0.0f);
        slowBands_.fill(0.0f);
        transientBands_.fill(0.0f);
        smoothedWaveform_.fill(0.0f);
        lastState_ = cryo::PlaybackState::Idle;
    }

    void SetCurrentTitle(const std::wstring& path) {
        const std::wstring displayName =
            std::filesystem::path(path).filename().wstring();
        SetWindowTextW(
            window_,
            displayName.empty() ? path.c_str() : displayName.c_str());
    }

    void ResetShuffleDeck() {
        shuffleBag_.clear();
        shuffleHistory_.clear();
        shuffleCycleStarted_ = false;
    }

    void PreparePlaylistForPath(const std::wstring& path) {
        const std::filesystem::path normalized = NormalizePath(path);
        const std::wstring folder = normalized.parent_path().wstring();
        if (!playlistLoaded_ ||
            _wcsicmp(folder.c_str(), playlistFolder_.c_str()) != 0) {
            playlistFolder_ = folder;
            playlist_.clear();
            playlistIndex_ = -1;
            playlistLoaded_ = false;
            playlistOpen_ = false;
            playlistScroll_ = 0;
            playlistHoverIndex_ = -1;
        } else {
            for (int index = 0; index < static_cast<int>(playlist_.size()); ++index) {
                if (_wcsicmp(
                        playlist_[static_cast<size_t>(index)].c_str(),
                        normalized.c_str()) == 0) {
                    playlistIndex_ = index;
                    break;
                }
            }
        }
        ResetShuffleDeck();
    }

    bool EnsurePlaylistReady() {
        if (!player_.HasFile()) {
            return false;
        }
        const std::filesystem::path current =
            NormalizePath(player_.CurrentPath());
        const std::wstring folder = current.parent_path().wstring();
        bool rebuilt = false;
        if (!playlistLoaded_ ||
            _wcsicmp(folder.c_str(), playlistFolder_.c_str()) != 0) {
            playlistFolder_ = folder;
            playlist_ = EnumerateMediaFiles(current.parent_path());
            playlistLoaded_ = true;
            rebuilt = true;
        }

        playlistIndex_ = -1;
        for (int index = 0; index < static_cast<int>(playlist_.size()); ++index) {
            if (_wcsicmp(
                    playlist_[static_cast<size_t>(index)].c_str(),
                    current.c_str()) == 0) {
                playlistIndex_ = index;
                break;
            }
        }
        if (playlistIndex_ < 0) {
            playlist_.push_back(current);
            std::sort(
                playlist_.begin(),
                playlist_.end(),
                [](const auto& left, const auto& right) {
                    return CompareFileNames(
                               left.filename().wstring(),
                               right.filename().wstring()) < 0;
                });
            rebuilt = true;
            for (int index = 0;
                 index < static_cast<int>(playlist_.size());
                 ++index) {
                if (_wcsicmp(
                        playlist_[static_cast<size_t>(index)].c_str(),
                        current.c_str()) == 0) {
                    playlistIndex_ = index;
                    break;
                }
            }
        }
        if (rebuilt) {
            ResetShuffleDeck();
        }
        return playlistIndex_ >= 0;
    }

    bool OpenPlaylistIndex(int index, bool play) {
        if (index < 0 || index >= static_cast<int>(playlist_.size())) {
            return false;
        }
        const std::filesystem::path& path =
            playlist_[static_cast<size_t>(index)];
        if (!player_.OpenFile(path.wstring(), 0.0, play)) {
            return false;
        }
        ResetVisualization();
        ResetTrackMetadata();
        playlistIndex_ = index;
        KeepPlaylistSelectionVisible();
        SetCurrentTitle(path.wstring());
        InvalidateRect(window_, nullptr, FALSE);
        return true;
    }

    void KeepPlaylistSelectionVisible() {
        const int count = static_cast<int>(playlist_.size());
        if (count <= 0 || playlistIndex_ < 0) {
            playlistScroll_ = 0;
            return;
        }
        if (playlistIndex_ < playlistScroll_) {
            playlistScroll_ = playlistIndex_;
        } else if (playlistIndex_ >=
                   playlistScroll_ + kPlaylistVisibleRows) {
            playlistScroll_ =
                playlistIndex_ - kPlaylistVisibleRows + 1;
        }
        playlistScroll_ = std::clamp(
            playlistScroll_,
            0,
            std::max(0, count - kPlaylistVisibleRows));
    }

    void RefillShuffleBag() {
        shuffleBag_.clear();
        shuffleHistory_.clear();
        for (int index = 0;
             index < static_cast<int>(playlist_.size());
             ++index) {
            if (index != playlistIndex_) {
                shuffleBag_.push_back(index);
            }
        }
        std::shuffle(shuffleBag_.begin(), shuffleBag_.end(), rng_);
        shuffleCycleStarted_ = true;
    }

    int NextShuffleIndex(bool automatic) {
        const int count = static_cast<int>(playlist_.size());
        if (count <= 1) {
            if (count == 0) {
                return -1;
            }
            return (!automatic || repeatMode_ == RepeatMode::All) ? 0 : -1;
        }
        if (shuffleBag_.empty()) {
            if (automatic && repeatMode_ == RepeatMode::Off &&
                shuffleCycleStarted_) {
                return -1;
            }
            RefillShuffleBag();
        }
        if (shuffleBag_.empty()) {
            return -1;
        }
        const int target = shuffleBag_.back();
        shuffleBag_.pop_back();
        return target;
    }

    bool NextTrack(bool automatic) {
        if (!EnsurePlaylistReady()) {
            return false;
        }
        const int count = static_cast<int>(playlist_.size());
        if (count == 0) {
            return false;
        }

        if (shuffleEnabled_) {
            const int current = playlistIndex_;
            const int target = NextShuffleIndex(automatic);
            if (target < 0) {
                return false;
            }
            if (current >= 0) {
                shuffleHistory_.push_back(current);
            }
            return OpenPlaylistIndex(target, true);
        }

        int target = playlistIndex_ + 1;
        if (target >= count) {
            if (repeatMode_ == RepeatMode::All || !automatic) {
                target = 0;
            } else {
                return false;
            }
        }
        return OpenPlaylistIndex(target, true);
    }

    bool PreviousTrack(bool restartIfLate) {
        if (!EnsurePlaylistReady()) {
            return false;
        }
        if (restartIfLate) {
            ResetVisualization();
            player_.Seek(0.0);
            return true;
        }

        const int count = static_cast<int>(playlist_.size());
        if (count == 0) {
            return false;
        }
        if (shuffleEnabled_) {
            while (!shuffleHistory_.empty()) {
                const int target = shuffleHistory_.back();
                shuffleHistory_.pop_back();
                if (target != playlistIndex_ &&
                    OpenPlaylistIndex(target, true)) {
                    return true;
                }
            }
            return OpenPlaylistIndex(
                (playlistIndex_ - 1 + count) % count, true);
        }
        return OpenPlaylistIndex(
            (playlistIndex_ - 1 + count) % count, true);
    }

    bool HandlePlaybackEnded() {
        if (repeatMode_ == RepeatMode::One && player_.HasFile()) {
            const std::wstring path = player_.CurrentPath();
            ResetVisualization();
            player_.OpenFile(path, 0.0, true);
            return true;
        }
        return NextTrack(true);
    }

    void CycleRepeatMode() {
        switch (repeatMode_) {
        case RepeatMode::Off:
            repeatMode_ = RepeatMode::All;
            break;
        case RepeatMode::All:
            repeatMode_ = RepeatMode::One;
            break;
        case RepeatMode::One:
            repeatMode_ = RepeatMode::Off;
            break;
        }
        SaveSettings();
        InvalidateRect(window_, nullptr, FALSE);
    }

    void ToggleShuffle() {
        shuffleEnabled_ = !shuffleEnabled_;
        ResetShuffleDeck();
        SaveSettings();
        InvalidateRect(window_, nullptr, FALSE);
    }

    void TogglePlaylistPanel() {
        const auto snapshot = player_.Snapshot();
        if (playlistOpen_) {
            playlistOpen_ = false;
            playlistHoverIndex_ = -1;
            InvalidateRect(window_, nullptr, FALSE);
            return;
        }
        if (snapshot.systemListening || !EnsurePlaylistReady()) {
            return;
        }
        playlistOpen_ = true;
        playlistHoverIndex_ = -1;
        playlistScroll_ = std::clamp(
            playlistIndex_ - kPlaylistVisibleRows / 2,
            0,
            std::max(
                0,
                static_cast<int>(playlist_.size()) -
                    kPlaylistVisibleRows));
        InvalidateRect(window_, nullptr, FALSE);
    }

    void ToggleSystemListenMode() {
        const bool enabling = !player_.SystemListening();
        playlistOpen_ = false;
        playlistHoverIndex_ = -1;
        ResetVisualization();
        if (enabling) {
            ResetTrackMetadata();
            metadataRequested_ = true;
            player_.SetSystemListen(true);
            SetWindowTextW(window_, L"系统音频");
        } else {
            player_.SetSystemListen(false);
            ResetTrackMetadata();
            if (player_.HasFile()) {
                SetCurrentTitle(player_.CurrentPath());
            } else {
                SetWindowTextW(window_, kAppName);
            }
        }
        InvalidateRect(window_, nullptr, FALSE);
    }

    void OpenPath(const std::wstring& path, bool play) {
        if (!player_.OpenFile(path, 0.0, play)) {
            return;
        }
        playlistOpen_ = false;
        playlistHoverIndex_ = -1;
        ResetVisualization();
        ResetTrackMetadata();
        PreparePlaylistForPath(path);
        SetCurrentTitle(path);
        InvalidateRect(window_, nullptr, FALSE);
    }

    void OpenRelative(int direction, bool restartPrevious) {
        if (!player_.HasFile()) {
            return;
        }
        try {
            if (direction > 0) {
                NextTrack(false);
            } else {
                PreviousTrack(restartPrevious);
            }
        } catch (...) {
            return;
        }
    }

    void LoadSettings() {
        DWORD theme = 1;
        DWORD themeSize = sizeof(theme);
        if (RegGetValueW(
                HKEY_CURRENT_USER,
                kSettingsKey,
                L"Theme",
                RRF_RT_REG_DWORD,
                nullptr,
                &theme,
                &themeSize) == ERROR_SUCCESS &&
            theme <= 1) {
            theme_ = static_cast<int>(theme);
        }

        DWORD storedVolume = 72;
        DWORD volumeSize = sizeof(storedVolume);
        if (RegGetValueW(
                HKEY_CURRENT_USER,
                kSettingsKey,
                L"Volume",
                RRF_RT_REG_DWORD,
                nullptr,
                &storedVolume,
                &volumeSize) == ERROR_SUCCESS &&
            storedVolume <= 100) {
            volume_ = static_cast<float>(storedVolume) / 100.0f;
            previousVolume_ = volume_;
        }
        muted_ = volume_ <= 0.001f;

        DWORD repeat = 0;
        DWORD repeatSize = sizeof(repeat);
        if (RegGetValueW(
                HKEY_CURRENT_USER,
                kSettingsKey,
                L"Repeat",
                RRF_RT_REG_DWORD,
                nullptr,
                &repeat,
                &repeatSize) == ERROR_SUCCESS &&
            repeat <= 2) {
            repeatMode_ = static_cast<RepeatMode>(repeat);
        }

        DWORD shuffle = 0;
        DWORD shuffleSize = sizeof(shuffle);
        if (RegGetValueW(
                HKEY_CURRENT_USER,
                kSettingsKey,
                L"Shuffle",
                RRF_RT_REG_DWORD,
                nullptr,
                &shuffle,
                &shuffleSize) == ERROR_SUCCESS &&
            shuffle <= 1) {
            shuffleEnabled_ = shuffle != 0;
        }
    }

    void SaveSettings() {
        HKEY key = nullptr;
        if (RegCreateKeyExW(
                HKEY_CURRENT_USER,
                kSettingsKey,
                0,
                nullptr,
                0,
                KEY_SET_VALUE,
                nullptr,
                &key,
                nullptr) != ERROR_SUCCESS) {
            return;
        }
        const DWORD theme = static_cast<DWORD>(theme_);
        const DWORD storedVolume = static_cast<DWORD>(
            std::lround((muted_ ? 0.0f : volume_) * 100.0f));
        const DWORD repeat = static_cast<DWORD>(repeatMode_);
        const DWORD shuffle = shuffleEnabled_ ? 1 : 0;
        RegSetValueExW(
            key,
            L"Theme",
            0,
            REG_DWORD,
            reinterpret_cast<const BYTE*>(&theme),
            sizeof(theme));
        RegSetValueExW(
            key,
            L"Volume",
            0,
            REG_DWORD,
            reinterpret_cast<const BYTE*>(&storedVolume),
            sizeof(storedVolume));
        RegSetValueExW(
            key,
            L"Repeat",
            0,
            REG_DWORD,
            reinterpret_cast<const BYTE*>(&repeat),
            sizeof(repeat));
        RegSetValueExW(
            key,
            L"Shuffle",
            0,
            REG_DWORD,
            reinterpret_cast<const BYTE*>(&shuffle),
            sizeof(shuffle));
        RegCloseKey(key);
    }

    void ApplyTitleBarTheme() {
        const BOOL dark = theme_ == 1 ? TRUE : FALSE;
        DwmSetWindowAttribute(
            window_,
            static_cast<DWMWINDOWATTRIBUTE>(kDarkTitleBarAttribute),
            &dark,
            sizeof(dark));
    }

    HINSTANCE instance_ = nullptr;
    HWND window_ = nullptr;
    ID2D1Factory* factory_ = nullptr;
    ID2D1HwndRenderTarget* renderTarget_ = nullptr;
    ID2D1SolidColorBrush* brush_ = nullptr;
    ID2D1LinearGradientBrush* shadowGradient_ = nullptr;
    int shadowGradientTheme_ = -1;
    ID2D1PathGeometry* playGeometry_ = nullptr;
    ID2D1PathGeometry* previousGeometry_ = nullptr;
    ID2D1PathGeometry* nextGeometry_ = nullptr;
    ID2D1PathGeometry* speakerGeometry_ = nullptr;
    ID2D1PathGeometry* themeGeometry_ = nullptr;
    ID2D1PathGeometry* diamondGeometry_ = nullptr;
    ID2D1PathGeometry* shuffleGeometry_ = nullptr;
    ID2D1PathGeometry* repeatGeometry_ = nullptr;
    ID2D1StrokeStyle* dottedStroke_ = nullptr;
    ID2D1StrokeStyle* roundStroke_ = nullptr;
    IDWriteFactory* writeFactory_ = nullptr;
    IDWriteTextFormat* titleFormat_ = nullptr;
    IDWriteTextFormat* artistFormat_ = nullptr;
    IDWriteTextFormat* albumFormat_ = nullptr;
    IDWriteTextFormat* playlistFormat_ = nullptr;
    ID2D1Bitmap* coverBitmap_ = nullptr;

    std::wstring initialFile_;
    cryo::AudioPlayer player_;
    cryo::TrackInfo trackInfo_;
    bool metadataRequested_ = false;
    bool coverDirty_ = false;
    int theme_ = 1;
    float volume_ = 0.72f;
    float previousVolume_ = 0.72f;
    bool muted_ = false;
    Hit hot_ = Hit::None;
    bool trackingMouse_ = false;
    bool draggingProgress_ = false;
    bool draggingVolume_ = false;
    float previewProgress_ = 0.0f;
    std::array<float, cryo::kAnalysisBands> smoothedBands_{};
    std::array<float, cryo::kAnalysisBands> loudnessBands_{};
    std::array<float, cryo::kAnalysisBands> fastBands_{};
    std::array<float, cryo::kAnalysisBands> slowBands_{};
    std::array<float, cryo::kAnalysisBands> transientBands_{};
    std::array<float, cryo::kWaveformPoints> smoothedWaveform_{};
    std::vector<std::filesystem::path> playlist_;
    std::wstring playlistFolder_;
    int playlistIndex_ = -1;
    bool playlistLoaded_ = false;
    bool playlistOpen_ = false;
    int playlistScroll_ = 0;
    int playlistHoverIndex_ = -1;
    RepeatMode repeatMode_ = RepeatMode::Off;
    bool shuffleEnabled_ = false;
    std::vector<int> shuffleBag_;
    std::vector<int> shuffleHistory_;
    bool shuffleCycleStarted_ = false;
    std::mt19937 rng_{static_cast<unsigned int>(
        std::chrono::steady_clock::now().time_since_epoch().count())};
    cryo::PlaybackState lastState_ = cryo::PlaybackState::Idle;
};

std::wstring FirstCommandLineFile() {
    int count = 0;
    wchar_t** arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    if (arguments == nullptr) {
        return {};
    }
    std::wstring result;
    if (count > 1) {
        result = arguments[1];
    }
    LocalFree(arguments);
    return result;
}

HWND FindExistingWindow() {
    return FindWindowW(kWindowClass, nullptr);
}

bool HandoffToExistingWindow(HWND existing, const std::wstring& path) {
    if (existing == nullptr || path.empty()) {
        return false;
    }
    COPYDATASTRUCT data{};
    data.dwData = 1;
    data.cbData = static_cast<DWORD>((path.size() + 1) * sizeof(wchar_t));
    data.lpData = const_cast<wchar_t*>(path.c_str());
    DWORD_PTR result = 0;
    return SendMessageTimeoutW(
               existing,
               WM_COPYDATA,
               0,
               reinterpret_cast<LPARAM>(&data),
               SMTO_ABORTIFHUNG | SMTO_BLOCK,
               1500,
               &result) != 0 &&
           result != 0;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    const std::wstring initialFile = FirstCommandLineFile();

    if (!initialFile.empty()) {
        HWND existing = FindExistingWindow();
        if (existing != nullptr && HandoffToExistingWindow(existing, initialFile)) {
            return 0;
        }
    }

    const HRESULT comResult =
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    PlayerWindow window;
    if (!window.Create(instance, initialFile)) {
        if (SUCCEEDED(comResult)) {
            CoUninitialize();
        }
        return 1;
    }
    const int result = window.Run();
    if (SUCCEEDED(comResult)) {
        CoUninitialize();
    }
    return result;
}
