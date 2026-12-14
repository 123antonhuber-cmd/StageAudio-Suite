# Changelog — StageLight

Alle relevanten Änderungen für die Produktiv-Veröffentlichung von **StageLight**.

## [1.0.0] – 2026-12-14
### Release-Bereitschaft
- Erster offizieller Produktiv-Release (`v1.0.0`, von `0.6.0`).
- Eingebettete Windows-Versionsinformationen (`VS_VERSION_INFO`: Hersteller `StageAudio`, Produktversion `1.0.0`) und einheitliches **StageLight**-Icon (`StageLight.ico`).
- Windows-Installer (`StageLight_Setup_v1.0.0.exe`) inkl. `web/`-Oberfläche, geschütztem `config/`-Ordner (`onlyifdoesntexist` bei Updates + Benutzer-Schreibrechte) und portables Release-Paket (`StageLight_v1.0.0_Windows_Portable.zip`).
- Deutsche Schnellstart-Anleitung unter `docs/SCHNELLSTART.md`.

### Funktionsumfang
- Native C++20 Win32 System-Tray-App mit direkter USB-HID-Ansteuerung des **FX5 USB-DMX Interfaces** (`VID 0x16C0 / PID 0x088B`).
- 40-Hz-DMX-Engine mit Gamma-Korrektur (`2,2`) und strikter 2-Ebenen-Architektur (Ebene A Frontlicht, Ebene B Backlight).
- Eingebetteter HTTP/1.1 & RFC-6455 WebSocket-Server auf **Port `8090`** für Browser-/Tablet-Web-UI (`web/index.html`) und direkte StagePlayer-Pro-Bridge (`/ws/stageplayer`).
- DMXControl-3-Importer, Beat-Clock, MIDI-Input-Steuerung und automatische/manuelle Backups (`backups/`).
