@echo off
setlocal enabledelayedexpansion

cd /d "%~dp0\.."

where git >nul 2>nul
if errorlevel 1 (
    echo [FEHLER] Git wurde nicht im PATH gefunden. Bitte Git for Windows installieren:
    echo   winget install --id Git.Git -e --source winget
    exit /b 1
)

where cmake >nul 2>nul
if errorlevel 1 (
    echo [FEHLER] CMake wurde nicht im PATH gefunden. Bitte CMake 3.22+ installieren:
    echo   winget install --id Kitware.CMake -e --source winget
    exit /b 1
)

echo === Konfiguriere StagePlayer Pro fuer Windows x64 (JUCE 8 + Steinberg ASIO SDK) ===
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
if errorlevel 1 exit /b 1

echo === Kompiliere StagePlayer Pro ^& StagePlayerProTests (Release) ===
cmake --build build --config Release --parallel
if errorlevel 1 exit /b 1

echo.
echo === Build erfolgreich! ===
echo App:   build\StagePlayerPro_artefacts\Release\StagePlayerPro.exe
echo Tests: build\StagePlayerProTests_artefacts\Release\StagePlayerProTests.exe
