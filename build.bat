@echo off
setlocal
cd /d "%~dp0"

if not exist build mkdir build

set SOURCES=src\main.cpp src\platform\platform_win32.cpp src\render\mesh.cpp src\render\renderer.cpp src\render\text_view.cpp src\render\hud.cpp src\world\terrain.cpp src\world\world.cpp src\world\editor.cpp src\game\character.cpp src\audio\audio.cpp src\tests\tests.cpp src\game\rpg.cpp

where cl >nul 2>nul
if %ERRORLEVEL% EQU 0 (
    echo [BUILD] Compilando Fase 6 com MSVC cl.exe...
    cl /nologo /std:c++20 /W4 /O2 /arch:AVX2 /EHsc /Isrc %SOURCES% /Fe:build\engine3d.exe /link /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup user32.lib gdi32.lib winmm.lib psapi.lib pdh.lib
    if %ERRORLEVEL% NEQ 0 exit /b %ERRORLEVEL%
    del *.obj 2>nul
    echo [BUILD] Sucesso: build\engine3d.exe
    exit /b 0
)

where g++ >nul 2>nul
if %ERRORLEVEL% EQU 0 (
    echo [BUILD] Compilando Fase 6 com MinGW g++...
    g++ -std=c++20 -Wall -Wextra -O3 -march=native -static -mwindows -Isrc %SOURCES% -o build\engine3d.exe -luser32 -lgdi32 -lwinmm -lpsapi -lpdh
    if %ERRORLEVEL% NEQ 0 exit /b %ERRORLEVEL%
    echo [BUILD] Sucesso: build\engine3d.exe
    exit /b 0
)

if errorlevel 1 (
    echo [BUILD] FALHOU!
    exit /b 1
)