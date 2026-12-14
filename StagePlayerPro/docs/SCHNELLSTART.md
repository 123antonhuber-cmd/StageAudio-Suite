# Schnellstart-Anleitung — StagePlayer Pro (v2.0.0)

**StagePlayer Pro** erweitert die Audio-/MIDI-Engine von StagePlayer um integrierte **Lichtsteuerung (StageLight-Bridge)**, **Click-Beat-Analyse** und direkte **Behringer WING Rack OSC-Steuerung**.

---

## 1. Installation
- **Windows-Installer:** `StagePlayerPro_Setup_v2.0.0.exe` ausführen.
- **SmartScreen-Hinweis:** Bei *„Unbekannter Herausgeber“* auf **Weitere Informationen → Trotzdem ausführen** klicken.
- **Portable-Version:** ZIP-Archiv in einen beliebigen Ordner entpacken und `StagePlayerPro.exe` starten.

---

## 2. Pro-Module einrichten
1. **StageLight (DMX-Bridge):**
   - **StageLight** zuerst starten (läuft im System-Tray auf Port `8090`).
   - In StagePlayer Pro unter `Setup ▾ → StageLight (DMX-Bridge)...` Host (`127.0.0.1`), Port (`8090`) und gewünschten Latenz-Vorlauf (`stageLightLeadMs`) prüfen und aktivieren.
   - Click-Spuren der Bibliothek analysieren (`beats.json`), anschließend Licht-Cues per Rechtsklick auf der Licht-Spur oder über `Licht-Bar` / `● Licht-Rec` setzen.
   - Bestehende DMXC3-MIDI-Lichtspuren lassen sich einzeln oder per Batch importieren und über den **Repertoire-Check** gegen die aktuelle StageLight-Szenenbibliothek prüfen.
2. **Behringer WING Rack (Direct OSC):**
   - Details zur Netzwerkkonfiguration stehen in der beiliegenden PDF-Anleitung: `docs/WING_Rack_Einrichtung_Anleitung.pdf`.
   - Unter `Setup ▾ → Behringer WING Rack (OSC)...` das Pult per Auto-Discovery finden, über **FX-Slots scannen** den Delay-Slot verifizieren und pro Song den Delay-Notenwert (`1/4`, `1/8`, `1/8d`, `3/8d`, `off`) in `wing.json` hinterlegen.
3. **Audio, MIDI & Web-Remote:**
   - Einrichtung wie bei StagePlayer Standard (`Setup ▾ → Audio-Interface & Ausgänge...`, `MIDI & Learn...`, Web-Remote Port `8080`).

---

## 3. Bühnen-Checkliste (vor Showbeginn)
- [ ] **StageLight** läuft im System-Tray; Status in `Setup ▾ → StageLight (DMX-Bridge)...` zeigt `Verbunden` inkl. Szenenanzahl.
- [ ] **WING OSC** erreicht das Pult; Delay-Tempo reagiert beim Songwechsel.
- [ ] **Repertoire-Check** meldet keine fehlenden Szenen-IDs oder fehlenden `beats.json`.
- [ ] **Live-Lock** vor Konzertbeginn aktivieren (sperrt Setup, Cue-Bearbeitung und versehentliches Verstellen).

---

## 4. Konfigurations- & Song-Dateien
- **Lokale Geräte-/Hardware-Config:** `%APPDATA%\StagePlayerPro\config.json` (inkl. `.bak.json`)
- **Portable Show-Daten:** `<Songs-Hauptordner>\stageplayer_library.json`
- **Pro-Dateien im jeweiligen Song-Ordner:** `beats.json`, `lights.json`, `wing.json`
- **Versionsinfo:** `Setup ▾ → Über StagePlayer Pro...`
