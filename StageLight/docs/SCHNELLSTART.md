# Schnellstart-Anleitung — StageLight (v1.0.0)

**StageLight** ist der native C++20 DMX-Lichtcontroller und die WebSocket-Bridge für **StagePlayer Pro** auf Windows.

---

## 1. Installation & Start
- **Windows-Installer:** `StageLight_Setup_v1.0.0.exe` ausführen.
  - Die Basis-Konfiguration (`config/app_config.json`, `config/patch.json`, `config/scenes.json`) wird mit installiert und bei späteren Updates **nicht** überschrieben.
- **Portable-Version:** ZIP-Archiv komplett entpacken (inkl. `web/`- und `config/`-Ordner) und `StageLight.exe` starten.
- **System-Tray:** StageLight startet unauffällig im Windows-Infobereich (Taskleiste unten rechts). Per Rechtsklick auf das Tray-Icon öffnest du die Web-UI, Backup-Funktionen, Status-Infos und den optionalen **Autostart**.

---

## 2. Hardware & Netzwerk
- **DMX-Interface:** **FX5 USB-DMX** (`VID 0x16C0 / PID 0x088B`) per USB anschließen (kein Zusatztreiber nötig, läuft direkt über Windows HID).
- **Web- & Bridge-Port:** Standard-Port **`8090`** (kollisionsfrei neben StagePlayer auf Port `8080`).
  - Browser-UI lokal: `http://127.0.0.1:8090`
  - StagePlayer-Pro-Bridge: `ws://127.0.0.1:8090/ws/stageplayer`

---

## 3. Wichtige CLI-Optionen (für Diagnose & Automation)
- `StageLight.exe --check` — Prüft Konfiguration, Patch, Szenen und FX5-Interface ohne Dauerbetrieb.
- `StageLight.exe --no-open` — Startet im Hintergrund, ohne beim Start den Browser zu öffnen.
- `StageLight.exe --port <Nr>` — Überschreibt temporär den HTTP/WebSocket-Port.
- `StageLight.exe --backup [Ziel]` / `--restore <Quelle>` — Sichert oder stellt die Konfiguration wieder her.

---

## 4. Konfigurationsdateien & Backups
- `config/app_config.json` — Port (`8090`), DMX-Bildrate, FX5-Parameter, Start-Look
- `config/patch.json` — DMX-Startadressen & Fixture-Profile
- `config/scenes.json` — Szenen, Paletten und Effekte (inkl. `scenes.bak.json`)
- `backups/` — Gespeicherte Konfigurations-Snapshots (über das Tray-Menü anlegbar)
