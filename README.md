# StageAudio Suite

Privates Monorepo der **StageAudio Live-Bühnenarchitektur** (Windows x64) — abgestimmt auf zuverlässigen Mehrspur-Betrieb mit **Behringer WING Rack**, **XR18**, **FX5 USB-DMX** und **BandHelper**.

## Enthaltene Programme

| Programm | Version | Aufgabenbereich | Handbuch |
| :--- | :--- | :--- | :--- |
| **StagePlayer Pro** | `v2.0.0` | Audio-Mehrspur- & MIDI-Live-Player, Timeline, StageLight-Bridge (`:8090`), Behringer WING Direct-OSC (`:2223`), Tablet Web-Remote (`:8080`), Hardware-Profile (`Live – WING` / `Zuhause – XR18`), Master/Backup-Redundanz | [StagePlayerPro_Handbuch.html](StagePlayerPro/docs/StagePlayerPro_Handbuch.html) |
| **StageLight** | `v1.0.0` | Headless FX5 USB-DMX Lichtcontroller (40 FPS, 161 Szenen, HTP/LTP-Layer, Audio-/Beat-Reactive, Live-Trigger-Leiste, MIDI-In, Web-UI & WebSocket-Bridge auf Port `8090`) | [StageLight_Handbuch.html](StageLight/docs/StageLight_Handbuch.html) |
| **StageSync** | `v1.0.0` | 3-2-1 Backup- & Sync-Werkzeug für Songs, Show-Datenbanken (`stageplayer_library.json`, `beats.json`, `lights.json`, `wing.json`) & StageLight-Configs mit NTFS-Hardlink-Snapshots und 1-Klick-Wiederherstellung | [StageSync_Handbuch.html](StageSync/docs/StageSync_Handbuch.html) |

## Architektur & Zusammenspiel

```text
BandHelper (iPad) ──MIDI──▶ StagePlayer Pro (Master / Backup LAN :45454)
                               ├── ASIO Multitrack Audio ──▶ WING USB / XR18
                               ├── Direct OSC (:2223)    ──▶ Behringer WING Rack (FX & Boost)
                               ├── WebSocket  (:8090)    ──▶ StageLight ──▶ FX5 USB-DMX
                               └── HTTP / WS  (:8080)    ──▶ Tablet / Smartphone Web-Remote

StageSync (3-2-1 Backup) ──▶ Backup-PC / USB-SSD / Cloud (inkl. NTFS-Versionierung)
```

## Lokal bauen, testen & Releases paketieren

Voraussetzungen (Windows x64):
- Visual Studio 2022 (BuildTools / Community / Professional / Enterprise) mit C++ Desktop-Workload
- CMake ≥ 3.22
- Git (für FetchContent von JUCE 8 und Steinberg ASIO SDK beim Erstbuild)
- Inno Setup 6 (für die `.exe`-Installer)

Komplette Suite inkl. aller Unit-Tests, Portables (`.zip`), Setup-Installer (`.exe`) und `SHA256SUMS.txt` bauen:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build_release_suite.ps1 -CleanObjs
```

Das Ergebnis landet im Ordner `StageAudio_Releases/`.

### StageLight CLI-Konfigurationsprüfung

```powershell
.\StageLight\build\StageLight.exe --check
```

## GitHub Actions CI / Release-Pipeline

Der Workflow [`.github/workflows/ci-release.yml`](.github/workflows/ci-release.yml) läuft automatisch bei jedem Push auf `main` und bei Pull Requests:
1. Baut **StagePlayer Pro** (lädt JUCE 8), **StageLight** und **StageSync** im Release-Modus (StagePlayer Pro vor StageSync, da StageSync denselben JUCE-Source-Cache mitnutzt).
2. Führt `StagePlayerProTests.exe`, `StageLightTests.exe`, `StageLight.exe --check` und `StageSyncTests.exe` aus.
3. Bei einem Git-Tag `v*` (z. B. `v2.0.0`) werden automatisch alle Installer + Portables über `scripts/build_release_suite.ps1 -SkipBuild -SkipTests` erzeugt und als **GitHub Release** angehängt.
