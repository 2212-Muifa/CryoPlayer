# CryoPlayer

[![License: MITNC-1.1](https://img.shields.io/badge/License-MITNC--1.1-red.svg)](https://github.com/the-shop/mitnc/blob/v1.1/LICENSE)
[![Windows](https://img.shields.io/badge/Windows-10%20%7C%2011%20x64-blue.svg)](#下载与安装)

CryoPlayer 是一个轻量、启动快速的 Windows 原生音频播放器。它不包含媒体库、广告、登录或推荐页面，打开音频文件后会直接显示封面、歌曲信息、实时频谱和必要的播放控件。

## 效果预览

| 墨黑主题 | 纸白主题 |
| :---: | :---: |
| ![墨黑主题](docs/images/cryoplayer-dark.png) | ![纸白主题](docs/images/cryoplayer-light.png) |

## 软件特色

- **原生轻量，打开就播**：使用 Windows 原生技术开发，不携带浏览器内核，不扫描整个音乐库，也不联网加载推荐或广告内容。
- **没有多余界面**：没有账号、媒体库、推荐页、弹窗通知和复杂设置；窗口只留下封面、歌曲信息、可视化效果和必要控件。
- **实时音频可视化**：播放时同步显示波形、频谱柱和鼓点瞬态曲线；频谱亮度反映当前频段强弱，瞬态峰值越大，线条与节点周围的辉光越明显。
- **支持视频文件中的音轨**：无需转换，可以直接播放 MP4、MKV、MOV、WebM 等文件里的音频，适合只听音乐或原声的场景。
- **格式覆盖广**：支持 MP3、FLAC、WAV、AAC/M4A、WMA、OGG、Opus、APE、AIFF 等常见音频格式。
- **自动识别歌曲信息**：自动读取并显示封面、曲名、作者和专辑，不需要手动整理显示内容。
- **完整的文件夹播放体验**：支持打开当前文件夹列表、上一首、下一首、列表循环、单曲循环和随机播放。
- **可以看见系统声音**：能够监听电脑当前正在播放的声音，把来自浏览器、视频软件或其他播放器的声音显示成频谱。
- **两套极简主题**：提供墨黑和纸白两种高对比界面，一键切换并自动记住选择。

## 播放与控制

- 底栏提供播放/暂停、停止、上一首、下一首、播放列表、随机播放、循环模式、系统监听、音量和主题切换。
- 点击或拖动进度条可以定位歌曲位置；点击音量区域可以静音，拖动音量条可以调节音量。
- 可以把文件直接拖进窗口，也可以把新的音频文件交给已经打开的 CryoPlayer。
- 支持鼠标操作，也支持键盘快捷键。

## 下载与安装

前往 [GitHub Releases](https://github.com/2212-Muifa/CryoPlayer/releases/latest) 下载最新版本。

### EXE 安装包（推荐）

1. 下载 `CryoPlayer-0.2.0-win64-Setup.exe`。
2. 双击运行安装程序，按提示完成安装。
3. 安装程序会创建开始菜单快捷方式，并将程序安装到当前用户目录。
4. 安装完成后，可以选择立即启动 CryoPlayer，或打开 Windows 默认应用设置。

在 Windows 10/11 中，系统只允许用户本人确认默认播放器。如果没有自动成为默认播放器，请打开：

**设置 → 应用 → 默认应用 → 按文件类型选择默认应用**

然后把 `.mp3`、`.flac`、`.wav` 等格式选择为 **Cryo Player**。

### ZIP 便携版

1. 下载并完整解压 `CryoPlayer-0.2.0-win64.zip`。
2. 进入解压后的文件夹，运行 `CryoPlayer.exe` 即可播放。

请不要只复制 `CryoPlayer.exe`，它需要同目录中的 DLL 文件才能工作。

## 支持格式

常见音频：

`MP3`、`WAV`、`FLAC`、`AAC`、`M4A`、`WMA`、`OGG`、`OGA`、`Opus`、`APE`、`AC3`、`AIFF/AIF`

可读取音轨的视频容器：

`MP4`、`M4V`、`MKV`、`MOV`、`MKA`、`WebM`

CryoPlayer 不显示视频画面，打开视频文件时只播放其中的音频。

## 使用方法

- 双击音频文件，或把文件拖进 CryoPlayer 窗口。
- 底栏左侧的列表按钮可以查看并选择当前文件夹中的其他歌曲。
- 底栏右侧的圆形按钮用于切换纸白/墨黑主题。
- 带波形的圆形按钮用于监听系统正在播放的声音；再次点击可返回本地播放。
- 音乐文件带有封面、作者和专辑信息时，会自动显示在窗口左侧。

## 快捷键

| 按键 | 功能 |
| --- | --- |
| `空格` | 播放 / 暂停 |
| `←` / `→` | 后退 / 前进 5 秒 |
| `Shift + ←` / `Shift + →` | 后退 / 前进 30 秒 |
| `↑` / `↓` | 增大 / 减小音量 |
| `M` | 静音 / 取消静音 |
| `T` | 切换主题 |
| `P` | 打开 / 收起播放列表 |
| `Esc` | 收起播放列表 |
| `S` | 切换随机播放 |
| `R` | 切换循环模式 |
| `L` | 开启 / 关闭系统音频监听 |

## 常见问题

### Windows 提示“已保护你的电脑”

当前安装包没有购买代码签名证书，Windows SmartScreen 可能提示未知发布者。选择“更多信息 → 仍要运行”即可。

### 双击文件后没有使用 CryoPlayer 打开

Windows 10/11 不允许安装程序静默修改默认播放器。请前往 **设置 → 应用 → 默认应用** 手动选择 Cryo Player。

### 打开文件后没有声音

检查窗口右下角的音量按钮是否处于静音状态，并确认 Windows 的输出设备选择正确。

### 播放 MP4/MKV 时没有画面

这是正常行为。CryoPlayer 是音频播放器，只播放容器中的音轨。

### 没有显示歌曲封面

部分文件没有内嵌封面。也可以在歌曲所在目录放置 `cover.jpg`、`cover.png`、`folder.jpg` 或与歌曲同名的 JPG/PNG 图片。

## 从源码构建

面向开发者的简要说明。

需要 Windows 10/11、C++20 编译器、CMake、Ninja 和 FFmpeg 开发库（`libavformat`、`libavcodec`、`libavutil`、`libswresample`）。推荐使用 MSYS2 UCRT64 环境。

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

仓库中的 `tools/package_release.ps1` 用于组装 Windows 发布目录，`tools/build_installer.ps1` 用于生成 EXE 安装包。

## 许可证

项目代码采用 [MIT + No Capture License 1.1](LICENSE)（MITNC-1.1）。`NC` 表示 **No Capture**，不是禁止商业使用；使用前请阅读完整的 `LICENSE`。

FFmpeg、MSYS2 UCRT64 运行库及其他第三方组件的许可证见 [THIRD_PARTY_NOTICES.md](packaging/THIRD_PARTY_NOTICES.md) 和 `packaging/licenses/`。
