cmake_minimum_required(VERSION 3.24)

project(CryoPlayer VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(PkgConfig REQUIRED)
pkg_check_modules(
    FFMPEG
    REQUIRED
    IMPORTED_TARGET
    libavformat
    libavcodec
    libavutil
    libswresample
)

set(CRYO_WARNING_FLAGS -Wall -Wextra -Wpedantic -Wno-cast-function-type)
set(CRYO_COMMON_DEFINITIONS UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)

add_library(
    CryoEngine
    SHARED
    src/player.cpp
    src/engine_exports.cpp
)
set_target_properties(CryoEngine PROPERTIES PREFIX "")
target_include_directories(CryoEngine PRIVATE src)
target_compile_definitions(
    CryoEngine
    PRIVATE
    ${CRYO_COMMON_DEFINITIONS}
    CRYO_ENGINE_BUILD
)
target_compile_options(CryoEngine PRIVATE ${CRYO_WARNING_FLAGS})
target_link_libraries(
    CryoEngine
    PRIVATE
    PkgConfig::FFMPEG
    mmdevapi
    ksguid
    ole32
    uuid
)
target_link_options(CryoEngine PRIVATE -static-libgcc -static-libstdc++)

add_executable(
    CryoPlayer
    WIN32
    src/main.cpp
    src/player_loader.cpp
    resources/app.rc
)
target_include_directories(CryoPlayer PRIVATE src)
target_compile_definitions(CryoPlayer PRIVATE ${CRYO_COMMON_DEFINITIONS})
target_compile_options(CryoPlayer PRIVATE ${CRYO_WARNING_FLAGS})
target_link_libraries(
    CryoPlayer
    PRIVATE
    d2d1
    dwrite
    dwmapi
    windowscodecs
    ole32
    uuid
    shlwapi
    shell32
    user32
    gdi32
    comdlg32
)
target_link_options(
    CryoPlayer
    PRIVATE
    -municode
    -static-libgcc
    -static-libstdc++
)
