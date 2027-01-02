# StageAudio Suite

Privates Monorepo der **StageAudio Live-Bühnenarchitektur** (Windows x64, Linux x86_64, macOS für StagePlayer Pro) — abgestimmt auf zuverlässigen Mehrspur-Betrieb mit **Behringer WING Rack**, **XR18**, **FX5 USB-DMX** und **BandHelper**.

## Enthaltene Programme

| Programm | Version | Aufgabenbereich | Handbuch |
| :--- | :--- | :--- | :--- |
| **StagePlayer Pro** | `v2.5.0` | Audio-Mehrspur- & MIDI-Live-Player, BandHelper Setlisten-Import (`.json`) & OSC (`:9000` inkl. Sender-IP-Filter), kategorisiertes Setup-Menü, Timeline, StageLight-Bridge (`:8090`), StageRec ASIO-Tap, Behringer WING Direct-OSC (`:2223`) inkl. Mikrofon Ansage-Boost, Tablet Web-Remote (`:8080`), Hardware-Profile (`Live – WING` / `Zuhause – XR18`), Master/Backup-Redundanz | [StagePlayerPro_Handbuch.html](StagePlayerPro/docs/StagePlayerPro_Handbuch.html) |
| **StageRec** | `v1.0.0` | Konfliktfreier 27-Kanal Multitrack-Recorder (WAV/FLAC/Poly-WAV RF64, Song-Sync, Daueraufnahme + Marker) & Virtual Soundcheck Player (inkl. WING OSC `MAIN`/`ALT` mit 4-fach Live-Schutz) | [StageRec_Handbuch.html](StageRec/docs/StageRec_Handbuch.html) |
| **StageLight** | `v1.0.0` | Headless FX5 USB-DMX Lichtcontroller (40 FPS, 161 Szenen, HTP/LTP-Layer, Audio-/Beat-Reactive, Live-Trigger-Leiste, MIDI-In, Web-UI & WebSocket-Bridge auf Port `8090`) | [StageLight_Handbuch.html](StageLight/docs/StageLight_Handbuch.html) |
| **StageSync** | `v1.1.0` | 3-2-1 Backup- & Sync-Werkzeug für Songs, Show-Datenbanken (`stageplayer_library.json`, `beats.json`, `lights.json`, `wing.json`) & StageLight-Configs mit NTFS-Hardlink-Snapshots, **Offline USB → Backup-PC Sync** und 1-Klick-Wiederherstellung | [StageSync_Handbuch.html](StageSync/docs/StageSync_Handbuch.html) |
| **WaveDeck** | `v1.5.0` | Pausen- & Zuspiel-Mediaplayer (Windows: .NET 8 WPF/WASAPI; Linux: C++20/JUCE 8 ALSA/JACK) mit Wellenform, Multi-Cue, 5-Band-EQ, 3 Browsern, 12 Themes, Touch-Dock, QR-Remote (`:18401` inkl. ausklappbarem `PAUSE / SET ENDE`-Bereich) und **StageLight-Bridge (`:8090`)** | [WaveDeck_Handbuch.html](WaveDeck/docs/WaveDeck_Handbuch.html) |

## Architektur & Zusammenspiel

```text
BandHelper (iPad) ──MIDI / OSC :9000──▶ StagePlayer Pro (Master / Backup LAN :45454)
                               ├── ASIO Multitrack Audio ──▶ WING USB / XR18
                               ├── Shared-Mem ASIO-Tap   ──▶ StageRec (WAV/FLAC/RF64 + VSC + WING ALT)
                               ├── Direct OSC (:2223)    ──▶ Behringer WING Rack (FX & Boost)
                               ├── WebSocket  (:8090)    ──▶ StageLight ──▶ FX5 USB-DMX
                               └── HTTP / WS  (:8080)    ──▶ Tablet / Smartphone Web-Remote

StageLight (:8090) ◀──HTTP── WaveDeck (Pausen-/Zuspiel-Player: PAUSE ENDE / SET ENDE)
StageSync (3-2-1 Backup) ──▶ Backup-PC / USB-SSD / Cloud (inkl. NTFS-Versionierung)
```

## Lokal bauen, testen & Releases paketieren

Voraussetzungen (Windows x64):
- Visual Studio 2022 (BuildTools / Community / Professional / Enterprise) mit C++ Desktop-Workload
- .NET 8 SDK (für **WaveDeck** & `WaveDeckTests`)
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
1. Baut **StagePlayer Pro** (Windows, Linux und macOS), **StageRec**, **StageLight**, **StageSync** und **WaveDeck** (Windows x64 und Linux x86_64) im Release-Modus.
2. Führt alle Unit-Tests (`StagePlayerProTests`, `StageRecTests`, `StageLightTests`, `StageLight --check`, `StageSyncTests`, `WaveDeckTests`, `WaveDeckLinuxTests`) aus.
3. Bei einem Git-Tag `v*` (z. B. `v2.9.0`) werden automatisch Windows-Installer/ZIPs, Linux-`.tar.gz`-Archive und das macOS-`.zip`-Bundle für StagePlayer Pro erzeugt und als **GitHub Release** angehängt.
