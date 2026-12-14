@echo off
setlocal enabledelayedexpansion

cd /d "%~dp0\.."

where cmake >nul 2>nul
if errorlevel 1 (
    echo [FEHLER] CMake wurde nicht im PATH gefunden. Bitte CMake 3.22+ installieren:
    echo   winget install --id Kitware.CMake -e --source winget
    exit /b 1
)

echo === Konfiguriere StageLight fuer Windows x64 (C++20 / MSVC) ===
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
if errorlevel 1 exit /b 1

echo === Kompiliere StageLight ^& StageLightTests (Release) ===
cmake --build build --config Release --parallel
if errorlevel 1 exit /b 1

echo.
echo === Build erfolgreich! ===
echo App:   build\Release\StageLight.exe
echo Tests: build\Release\StageLightTests.exe
