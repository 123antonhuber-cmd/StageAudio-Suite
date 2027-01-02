# Schnellstart-Anleitung — StagePlayer Pro (v2.5.0)

**StagePlayer Pro** erweitert die Audio-/MIDI-Engine von StagePlayer für **Windows, Linux und macOS** um **BandHelper Setlisten-Import (`.json`) & OSC-Fernsteuerung (`UDP :9000`)**, integrierte **Lichtsteuerung (StageLight-Bridge)**, **StageRec ASIO-Bridge** und direkte **Behringer WING Rack OSC-Steuerung** (inkl. Mikrofon Ansage-Boost).

---

## 1. Installation
- **Windows-Installer:** `StagePlayerPro_Setup_v2.5.0.exe` ausführen.
- **SmartScreen-Hinweis:** Bei *„Unbekannter Herausgeber“* auf **Weitere Informationen → Trotzdem ausführen** klicken.
- **Portable-Version:** `StagePlayerPro_v2.5.0_Windows_Portable.zip` in einen beliebigen Ordner entpacken und `StagePlayerPro.exe` starten.
- **Linux / macOS:** Über die Release-Archive (`.tar.gz` bzw. `StagePlayerPro.app` im `.zip`) oder `scripts/build_macos.sh` starten.

---

## 2. Pro-Module einrichten
1. **BandHelper OSC-Fernsteuerung (`UDP :9000`, parallel zu MIDI):**
   - Unter `Setup ▾ → Fernsteuerung (MIDI / OSC) → OSC-Fernsteuerung (BandHelper)...` aktivieren (Standardport `9000`, Unicast & Broadcast).
   - Songauswahl per Name (`/stageplayer/song <Songtitel>`) oder ID (`/stageplayer/song/id <ID>`); Transport via `/stageplayer/startstop` (5-s-Doppeltrigger-Stopp) und `/stageplayer/havarie`.
   - **Sender-IP-Filter:** Bis zu 4 BandHelper-Geräte (Name + feste IP) eintragen — auch bequem per `← Letzte IP`. Im Live-Betrieb per 2 Klicks unter `Setup ▾ → Fernsteuerung (MIDI / OSC) → OSC-Sender-Filter` auf ein einzelnes Gerät begrenzen (auch im `Live-Lock` möglich), damit Live-Sharing keine doppelten Trigger auslöst.
   - **Setlisten-Import (`.json`):** BandHelper-Projektexporte direkt über `Playlist → Bearbeiten... → BandHelper Import...` oder `Setup ▾ → Backup & Show-Export → BandHelper Setlisten importieren (.json)...` übernehmen (inkl. Runden/Sets, optionalen Pausen, OSC-/Namens-Matching und Live-Vorschau).
2. **StageLight (DMX-Bridge):**
   - **StageLight** zuerst starten (läuft im System-Tray auf Port `8090`).
   - Unter `Setup ▾ → Bühnentechnik (WING / StageLight) → StageLight (DMX-Bridge)...` Host (`127.0.0.1`), Port (`8090`) und gewünschten Latenz-Vorlauf (`stageLightLeadMs`) prüfen und aktivieren.
   - Click-Spuren der Bibliothek analysieren (`beats.json`), anschließend Licht-Cues per Rechtsklick auf der Licht-Spur oder über `Licht-Bar` / `● Licht-Rec` setzen.
   - Bestehende DMXC3-MIDI-Lichtspuren lassen sich einzeln oder per Batch importieren und über den **Repertoire-Check** gegen die aktuelle StageLight-Szenenbibliothek prüfen.
3. **Behringer WING Rack (Direct OSC & Mikrofon Ansage-Boost):**
   - Details zur Netzwerkkonfiguration stehen in der beiliegenden PDF-Anleitung: `docs/WING_Rack_Einrichtung_Anleitung.pdf`.
   - Unter `Setup ▾ → Bühnentechnik (WING / StageLight) → Behringer WING Rack (OSC)...` das Pult per Auto-Discovery finden, über **FX-Slots scannen** den Delay-Slot verifizieren und pro Song den Delay-Notenwert (`1/4`, `1/8`, `1/8d`, `3/8d`, `off`) in `wing.json` hinterlegen.
   - **Mikrofon Ansage-Boost:** Bis zu **4 Kanäle** (`CH 1..40`) frei wählen (`Kanäle laden` liest Namen vom Pult), gemeinsamen Boost (`0,5–10,0 dB`) festlegen und optional Automatik aktivieren (Start → sofort Normal-Pegel, Stopp/Ende → nach `500 ms` Ansage-Pegel). Der Status-Button in der oberen Hauptleiste (`MIC NORMAL` / `ANSAGE +X.X dB`) und in der Web-Remote schaltet jederzeit manuell um (auch im `Live-Lock`).
4. **Audio, Hardware-Profile, MIDI & Web-Remote:**
   - Audio & Hardware-Profile: `Setup ▾ → Audio & Hardware → Audio-Interface & Ausgänge...` / `Hardware-Profile (WING / XR18)...` / `StageRec Audio-Bridge (ASIO-Tap 1–48) aktiv`.
   - MIDI & BandHelper Bank+PC: `Setup ▾ → Fernsteuerung (MIDI / OSC) → MIDI & Learn...`.
   - Tablet-/Handy-Steuerung: Button `Web-Remote` (Port `8080`, inkl. QR-Code und Ansage-Boost-Button).

---

## 3. Bühnen-Checkliste (vor Showbeginn)
- [ ] **StageLight** läuft im System-Tray; Status in `Setup ▾ → Bühnentechnik (WING / StageLight) → StageLight (DMX-Bridge)...` zeigt `Verbunden` inkl. Szenenanzahl.
- [ ] **BandHelper OSC** (falls genutzt): Port `9000` lauscht, richtiger **`OSC-Sender-Filter`** aktiv (`Nur <Name>` bzw. `Eingetragene`), kurzes Test-Paket geprüft.
- [ ] **WING OSC & Ansage-Boost**: Pult erreichbar; Delay-Tempo reagiert beim Songwechsel; `MIC`-Button zeigt Normal-/Ansage-Status ohne Fehler.
- [ ] **Repertoire-Check** meldet keine fehlenden Szenen-IDs oder fehlenden `beats.json`.
- [ ] **Live-Lock** vor Konzertbeginn aktivieren (sperrt Setup & Cue-Bearbeitung; `MIC`-Boost und `OSC-Sender-Filter` bleiben bedienbar).

---

## 4. Konfigurations- & Song-Dateien
- **Lokale Geräte-/Hardware-Config:** `%APPDATA%\StagePlayerPro\config.json` (inkl. `.bak.json`)
- **Offline-Szenen-Cache (StageLight):** `%APPDATA%\StagePlayerPro\stagelight_scenes_cache.json`
- **Portable Show-Daten:** `<Songs-Hauptordner>\stageplayer_library.json`
- **Pro-Dateien im jeweiligen Song-Ordner:** `beats.json`, `lights.json`, `wing.json`
- **Versionsinfo:** `Setup ▾ → Über StagePlayer Pro...`
