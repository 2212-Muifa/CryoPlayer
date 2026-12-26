# CryoPlayer 0.2

[![License: MITNC-1.1](https://img.shields.io/badge/License-MITNC--1.1-red.svg)](https://github.com/the-shop/mitnc/blob/v1.1/LICENSE)

一个无菜单、无说明文字的 Windows 原生音频播放器原型。界面使用 Win32 与 Direct2D，音频输出使用 WASAPI 共享模式，解码使用 FFmpeg，实时频谱与波形根据播放时间线对应的 PCM 计算。

## 当前功能

- 常规高对比播放/暂停图标，以及停止、进度定位、音量与静音。
- 自动读取曲名、作者、专辑和内嵌封面，在左侧无边框信息区展示；没有内嵌封面时尝试同目录的 `cover`、`folder`、`front` 或同名 JPG/PNG。
- 左侧信息区与右侧频谱同高，宽度约占 38%，左/右面积比约 0.61，不超过右侧的三分之二；窗口默认加大到约 760 × 356 逻辑像素。
- 纸白、墨黑两套黑白强对比主题，右侧圆形半明半暗图标切换并记住选择。早期方案中的“冷锋蓝”已按最终视觉要求替换为纯黑白灰。
- 频谱区没有外围面板和大边框，保留覆盖整个窗口的低对比度点阵底纹。
- 底部灰阶频谱是 64 根彼此分开的柱体，保留未经频率加权的真实全频段能量；柱体亮度严格跟随对应频段响度，从暗灰连续变化到亮灰，但没有达到纯白，以便前景白色瞬态线始终保持对比；只在左右两侧做轻微羽化，没有纵向渐变。
- 黑白部分不再使用矩形柱，改为细垂直黑白线，只表示鼓频段的正向瞬态：快包络与慢包络的差值检测响度突然增加，主范围约 45–180 Hz，200–350 Hz 只保留少量鼓体权重。
- 瞬态垂直线与灰色频谱柱是同一基线上的两个独立数据系列：纯白/纯黑线从底部独立向上，不绑定、不堆叠在灰柱顶端；两者重叠显示，节点链连接瞬态线顶部。
- 灰色频谱柱最大高度约为频谱区的 17%，鼓频瞬态线高度上限约为频谱区的 48%，并把正向瞬态映射增益提高，使强底鼓的线条可以达到频谱区中部以上的位置。
- 中高频不进入白色瞬态线，但仍完整保留在灰色频谱柱中。
- 墨黑主题使用黑底、灰白柱体和白色波形；纸白主题使用白底、灰黑柱体和黑色波形，界面不使用蓝色调。
- 进度条按旧版 WMP 的紧凑播放器样式制作：更细的连续轨道、左侧已播放段和小圆形滑块。
- 底部控制栏没有方形按钮底框、悬停方框或方形调色块；悬停反馈为平滑圆形，音量拖动点也是圆形。
- 底栏提供圆形系统监听按钮：通过 WASAPI Loopback 捕获默认声卡当前混音，只用于频谱、鼓点瞬态和示波器分析，不再次输出到扬声器，因此不会产生回音。
- 开启系统监听时自动释放本地解码与播放，左侧显示默认音乐图形，进度与本地控制暂时禁用；再次关闭后从原歌曲的原播放位置继续，并重新读取封面和元数据。
- 解码结果统一转换为 48 kHz 双声道浮点 PCM，再转换到声卡的混音格式。
- WASAPI 50 ms 共享模式缓冲区、解码和输出分离、预缓冲启动。
- FFmpeg 支持 MP3、WAV、FLAC、AAC、M4A、WMA、OGG、Opus、APE、AC3、AIFF/AIF 等音频文件，以及 MP4、MKV、MOV、WebM 等容器的默认音轨；不显示视频画面。
- 底栏提供无文字的列表按钮，点按后可在当前文件夹的排序队列中直接选择曲目，并支持滚轮浏览；再次点按、按 `P` 或按 `Esc` 可收起列表。
- 播放文件时可使用文件夹内排序队列、上一首、下一首、列表循环、单曲循环和随机播放；目录只在首次导航、打开列表或自然续播时读取，不在启动时扫描。
- 顺序模式下自然播放到末尾会停止，列表循环会回到第一首，单曲循环重播当前曲目；随机播放会先走完一轮不重复曲目再按循环模式决定是否继续。
- 再次双击文件时，通过本机窗口消息交给已有窗口打开。
- 支持拖动文件进窗口、空格播放暂停、方向键定位与调节音量、`M` 静音、`T` 切换主题、`P` 展开列表、`S` 切换随机播放、`R` 切换循环模式、`L` 切换系统音频监听。

界面没有按钮标签、工具提示、菜单或设置页。系统标题栏显示当前文件名；左侧只展示歌曲自身携带的封面、曲名、作者和专辑等元数据内容。

## 启动结构

`CryoPlayer.exe` 只包含窗口和绘制代码。FFmpeg 与播放内核放在 `CryoEngine.dll` 中：

1. 程序先创建并显示窗口。
2. 窗口出现后才加载 `CryoEngine.dll`。
3. 引擎加载 FFmpeg 依赖并建立解码、输出线程。
4. 第一批 PCM 进入缓冲后启动声卡输出，频谱按实际输出位置读取 PCM 历史。

这使 FFmpeg 的大量 DLL 不阻塞第一帧，但也意味着安装目录必须完整；不要只复制 exe。

## 安装与文件关联

源码仓库不提交编译后的可执行文件。使用发布包时，先解压完整的 Windows 便携包，再在包含 `CryoPlayer.exe`、`CryoEngine.dll` 和运行库的目录中运行：

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Install.ps1
```

脚本会把程序复制到 `%LOCALAPPDATA%\Programs\CryoPlayer`，登记打开方式、应用能力和卸载信息，然后打开 Windows 默认应用页面。Windows 10/11 不允许安装器悄悄夺取默认身份，因此用户仍需在系统界面确认。

只把经过确认的音频扩展名列入默认应用能力。MP4、MKV、MOV 等视频容器只登记“打开方式”，避免用户误把它们全部交给一个不显示画面的播放器。

卸载：

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$env:LOCALAPPDATA\Programs\CryoPlayer\Uninstall.ps1"
```

## 从源码构建

依赖：C++20 编译器、CMake、Ninja、FFmpeg 开发库（libavformat、libavcodec、libavutil、libswresample）。

```powershell
cmake -S . -B work/build-min -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build work/build-min --parallel
```

推荐使用 MSYS2 UCRT64 工具链。运行 `tools/build_minimal_ffmpeg.sh` 可生成体积较小的 FFmpeg 运行库；脚本会在当前仓库的 `work/ffmpeg-src` 读取 FFmpeg 9.1 源码，并把构建结果安装到 `work/ffmpeg-min`。配置 CMake 时把 `work/ffmpeg-min/lib/pkgconfig` 加入 `PKG_CONFIG_PATH`。

运行时除 `CryoPlayer.exe` 和 `CryoEngine.dll` 外，还需要 `libwinpthread-1.dll` 以及 FFmpeg 的 `avcodec`、`avformat`、`avutil`、`swresample` DLL。这些生成物均在 `.gitignore` 中，不会被提交到源码仓库；正式发布时应作为完整运行包或 GitHub Release 附件提供。

`.github/workflows/windows-ci.yml` 会在 GitHub 上使用 MSYS2 UCRT64 与 FFmpeg 包执行 Release 编译，检查 `CryoPlayer.exe` 和 `CryoEngine.dll` 是否生成，并解析仓库中的所有 PowerShell 脚本。

## 生成 Windows 发布包

`tools/package_release.ps1` 会把 UI、引擎、FFmpeg 运行库、UCRT64 运行库、图标、安装脚本、项目 `LICENSE`、第三方许可证说明和 README 组装成可直接运行的发布目录。发布包根目录的 `LICENSE` 是项目自身的 MITNC-1.1 许可证；`licenses/` 目录保存第三方组件许可证。示例：

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\tools\package_release.ps1 `
  -BuildDir .\work\build-min `
  -FFmpegBinDir .\work\ffmpeg-min\bin `
  -UCRT64BinDir .\work\msys64\msys64\ucrt64\bin `
  -OutputDir .\outputs\CryoPlayer-0.2.0-win64 `
  -Force -Zip
```

安装脚本会优先使用发布目录中的 `CryoPlayer-Mono.ico`；从仓库运行时会回退到 `resources/app.ico`。图标源文件可用 `python tools/make_icon.py` 重新生成。

## 已知边界与后续工作

- 这是第一版可运行原型，界面交互和常见格式已实测；尚未建立覆盖所有编码配置的自动测试矩阵。
- 加密或受 DRM 保护的文件、损坏文件以及 FFmpeg 未编译的解码器不在承诺范围内。
- 蓝牙设备的声学延迟无法被 WASAPI 完全获知；频谱与播放器输出时间线同步。
- 面向发布的运行包使用按需编译的 FFmpeg 9.1 共享库，只包含文件协议、音频解封装器和音频解码器，配置输出为 LGPL 2.1 或更新版本；公开分发前仍需履行对应源码/重链接义务，并单独评估 AAC、MP3 等音频编码的专利许可。
- 冷启动仍有优化空间。最终验收需要在目标机器上对首帧可见时间、首批 PCM 提交时间和 WMP 旧版基线分别做多轮冷/热启动测量。

## 许可证

本项目采用 [MIT + No Capture License 1.1](LICENSE)（MITNC-1.1，SPDX：`LicenseRef-MITNC-1.1`）。`NC` 表示 **No Capture**，不是 NonCommercial；商业使用、修改、fork 和转售对非排除主体仍然允许。

MITNC-1.1 按行为排除以下主体：利用公开第三方作品训练通用或基础模型后，对公众封锁或降级合法研究、同时保持内部模型不受限；或者将前沿能力仅向邀请制、特选或政府指定伙伴开放，而不以公开可得、非歧视的条款提供实质等效的能力。该许可证保留文本与数据挖掘权利，并包含安全港、30 天可验证纠正恢复和下游合规用户保护条款。

MITNC-1.1 不是 SPDX 标准许可证，也不是 OSI 认证的开源许可证，因此 GitHub 会将其识别为 `Other`。项目使用的 FFmpeg、MSYS2 UCRT64 运行库及其他第三方组件仍分别遵循各自许可证，详见 [THIRD_PARTY_NOTICES.md](packaging/THIRD_PARTY_NOTICES.md) 与 `packaging/licenses/`。
