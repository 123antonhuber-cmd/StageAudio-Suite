# StageLight — Schlanker C++20 DMX-Controller für Intel/Windows PC

**StageLight** ist ein maßgeschneiderter, ausfallsicherer DMX-Lichtcontroller für den Live-Einsatz auf der Bühne mit direkter USB-HID-Ansteuerung des **FX5 USB-DMX Interfaces** (`VID 0x16C0 / PID 0x088B`), eingebettetem HTTP/WebSocket-Server auf **Port `8090`** für Tablets/Smartphones sowie direkter WebSocket-Kopplung an **StagePlayer** (`Port 8080`).

---

## Kernarchitektur

- **Native C++20-Executable ohne externe Laufzeit-Abhängigkeiten:** Verwendet direkt die Win32 APIs (`hid.lib`, `setupapi.lib`, `ws2_32.lib`, `winmm.lib`) für maximale Stabilität auf dem Bühnen-PC.
- **Strikte 2-Ebenen-Architektur:**
  - **Ebene A (Frontlicht):** 2× Stairville Octagon Theater CW/WW 36x1W – geschützt vor Hintergrund-Mustern und Backlight-Blackouts.
  - **Ebene B (Backlight):** 8× Stairville Tri Flat PAR Profile 18x3W 25° – zuständig für Grundstimmungen, Wellenfunktionen und Lauflicht-Patterns.
- **40-Hz-DMX-Engine & Gamma-Korrektur (2,2):** Flüssige Crossfades und natürliches Dimmverhalten im unteren Wertebereich.
- **Entkoppelte Web-Oberfläche (Port `8090`):** Kollisionsfrei neben `StagePlayer` (Port `8080`) und Mixing Station (`8080` extern/optional).

---

## Verzeichnisstruktur

```text
StageLight/
├── CMakeLists.txt
├── README.md
├── config/
│   ├── app_config.json    # Server-Port (8090), DMX-FPS, FX5-Parameter, Auto-Start-Look
│   ├── patch.json         # Fixture-Profile, Kanalmodi & DMX-Startadressen
│   └── scenes.json        # Modularer Szenen-Baukasten (Paletten, Muster, Teiler)
├── docs/
│   ├── PROTOCOL.md        # WebSocket- & JSON-Verträge (StageLight <-> StagePlayer / Web-UI)
│   └── ROADMAP.md         # Phasenplan (Phase 0 bis Phase 9)
├── scripts/
│   └── build_windows.bat  # Release-Build für Windows x64 (VS 2022)
├── src/
│   ├── Dmx/               # FX5 USB-HID Treiber & DMX-Patch (ab Phase 1)
│   ├── Engine/            # 40-Hz-Render-Loop, Layer A/B, Gamma, Beat-Clock (ab Phase 1)
│   ├── Util/              # Win32 Plattform-Header & Hilfsfunktionen
│   ├── Web/               # Eingebetteter HTTP/1.1 & RFC-6455 WebSocket-Server (ab Phase 1)
│   └── main.cpp           # Einstiegspunkt & Diagnose (--check)
├── tests/
│   └── test_main.cpp      # Automatisierte Unit-Tests
└── web/
    └── index.html         # Browser- & Tablet-Bedienoberfläche
```

---

## Kompilieren & Testen (Windows x64)

```bat
scripts\build_windows.bat
```

Oder manuell per CMake:

```bat
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
build\Release\StageLightTests.exe
build\Release\StageLight.exe --check
```
