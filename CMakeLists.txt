cmake_minimum_required(VERSION 3.20)
project(engine3d LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(engine3d
    src/main.cpp
    src/platform/platform_win32.cpp
    src/render/mesh.cpp
    src/render/renderer.cpp
    src/render/text_view.cpp
    src/render/hud.cpp
    src/world/terrain.cpp
    src/world/world.cpp
    src/world/editor.cpp
    src/game/character.cpp
    src/tests/tests.cpp
    src/audio/audio.cpp
    src/game/rpg.cpp
)

target_include_directories(engine3d PRIVATE src)

if(MSVC)
    target_compile_options(engine3d PRIVATE /W4 /O2 /arch:AVX2)
    target_link_options(engine3d PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
else()
    target_compile_options(engine3d PRIVATE -Wall -Wextra -O3 -march=native -static -mwindows)
endif()

target_link_libraries(engine3d PRIVATE user32 gdi32 winmm psapi pdh)