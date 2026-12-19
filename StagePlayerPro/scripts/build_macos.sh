#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
cd "${PROJECT_DIR}"

# 1. CMake lokalisieren (oder portables offizielles CMake lokal bereitstellen, falls nicht installiert)
if command -v cmake >/dev/null 2>&1; then
    CMAKE_BIN="$(command -v cmake)"
elif [ -x "/Applications/CMake.app/Contents/bin/cmake" ]; then
    CMAKE_BIN="/Applications/CMake.app/Contents/bin/cmake"
elif [ -x "${PROJECT_DIR}/.tools/cmake-3.31.6-macos-universal/CMake.app/Contents/bin/cmake" ]; then
    CMAKE_BIN="${PROJECT_DIR}/.tools/cmake-3.31.6-macos-universal/CMake.app/Contents/bin/cmake"
else
    echo "Kein systemweites CMake gefunden – lade portables CMake 3.31.6 nach .tools/ herunter..."
    mkdir -p "${PROJECT_DIR}/.tools"
    curl -fL "https://github.com/Kitware/CMake/releases/download/v3.31.6/cmake-3.31.6-macos-universal.tar.gz" \
        -o "${PROJECT_DIR}/.tools/cmake.tar.gz"
    tar -xzf "${PROJECT_DIR}/.tools/cmake.tar.gz" -C "${PROJECT_DIR}/.tools"
    rm -f "${PROJECT_DIR}/.tools/cmake.tar.gz"
    CMAKE_BIN="${PROJECT_DIR}/.tools/cmake-3.31.6-macos-universal/CMake.app/Contents/bin/cmake"
fi

echo "Verwende CMake: ${CMAKE_BIN}"

# 2. Optional Demo-Song generieren, falls Skript existiert und noch nicht vorhanden
if [ ! -d "${PROJECT_DIR}/DemoSongs/001_Demo_Rock_120BPM" ] && [ -f "${PROJECT_DIR}/scripts/generate_demo_song.py" ]; then
    python3 "${PROJECT_DIR}/scripts/generate_demo_song.py"
fi

# 3. CMake Konfiguration (lädt JUCE 8 via FetchContent automatisch herunter)
"${CMAKE_BIN}" -S "${PROJECT_DIR}" -B "${PROJECT_DIR}/build" -DCMAKE_BUILD_TYPE=Release

# 4. Kompilieren mit allen verfügbaren CPU-Kernen
JOBS="$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"
"${CMAKE_BIN}" --build "${PROJECT_DIR}/build" --config Release --target StagePlayerPro StagePlayerProTests -j "${JOBS}"

echo ""
echo "Build erfolgreich abgeschlossen!"
echo "App-Bundle: ${PROJECT_DIR}/build/StagePlayerPro_artefacts/Release/StagePlayerPro.app"
echo "Starten mit: open \"${PROJECT_DIR}/build/StagePlayerPro_artefacts/Release/StagePlayerPro.app\""
