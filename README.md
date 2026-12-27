# CryoPlayer

[![License: MITNC-1.1](https://img.shields.io/badge/License-MITNC--1.1-red.svg)](https://github.com/the-shop/mitnc/blob/v1.1/LICENSE)
[![Windows](https://img.shields.io/badge/Windows-10%20%7C%2011%20x64-blue.svg)](#下载与安装)

CryoPlayer 是一个轻量、启动快速的 Windows 原生音频播放器。它不包含媒体库、广告、登录或推荐页面，打开音频文件后会直接显示封面、歌曲信息、实时频谱和必要的播放控件。

## 效果预览

| 墨黑主题 | 纸白主题 |
| :---: | :---: |
| ![墨黑主题](docs/images/cryoplayer-dark.png) | ![纸白主题](docs/images/cryoplayer-light.png) |

## 主要功能

- 支持常见音频文件，以及 MP4、MKV、MOV、WebM 等视频容器中的音频轨道。
- 自动显示封面、曲名、作者和专辑；歌曲没有封面时也会显示默认图案。
- 实时显示波形、频谱和瞬态曲线。
- 支持播放、暂停、停止、进度定位、音量和静音。
- 支持当前文件夹列表播放、上一首、下一首、列表循环、单曲循环和随机播放。
- 支持纸白、墨黑两套主题。
- 可以监听系统正在播放的声音，并显示其实时频谱。
- 支持把文件拖进窗口，也可以用快捷键控制。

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
