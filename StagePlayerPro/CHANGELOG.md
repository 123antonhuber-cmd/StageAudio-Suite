# Changelog — StagePlayer Pro

Alle relevanten Änderungen für die Produktiv-Veröffentlichung von **StagePlayer Pro**.

## [2.5.0] – 2027-01-02
### Live-Lock 2×-Start, MIDI CC-only, Show Log & Linux-Build-Fix
- **Live-Lock Doppelklick-Start (App & Web-Remote):** Im Live-Lock lässt sich ein Song bewusst per Doppelklick/2×-Trigger starten.
- **MIDI CC-only Start/Stop:** Option, Transport-Start/Stop ausschließlich über MIDI-Control-Change auszulösen.
- **Show Log Transport-Tracking:** Erfassung von Auslösequelle und Gerät bei Transport-Aktionen (inkl. `EngineVerifyTests`).
- **Linux-Build-Fix (`BandHelperImporter`):** Eindeutiger `int64_t`-Cast für `juce::var` unter Linux.

## [2.4.0] – 2026-12-29
### BandHelper Setlisten-Import (`.json`)
- **BandHelper Setlisten-Import (`.json`):** Direkter Import von BandHelper-Projektexporten (inkl. `set_list`, `set_list_set_name`, `set_list_pause_name`, `song` und `midi_preset`; PHP-typische leere Arrays `[]` werden sicher verarbeitet).
- **3-stufiges Song-Matching:**
  1. Verknüpfte StagePlayer-OSC-Presets (`/stageplayer/song`, `/stageplayer/song/name`, `/stageplayer/song/id`),
  2. exakter Titel- oder Ordnername (`SongLibraryManager::findByNameOrFolder`),
  3. normalisierter Name (Umlaute/Diakritika, Apostrophe, Satzzeichen und Klammerzusätze).
- **Auswahl- & Vorschau-Dialog (`BandHelperImportDialog`):** Durchsuchbare Setlisten-Liste, Sortierung nach Favoriten und neuestem Änderungsdatum, Vorauswahl (`Alle`, `Keine`, `Nur Favoriten`), Live-Vorschau mit Treffer-Badges (`OSC`, `Name`, `Ähnlich`, `FEHLT`) sowie Optionen für **Runden / Sets übernehmen**, **Pausen (`~`) als Runde**, **Leere Runden ausblenden** und **Gleiche Playlist-Namen überschreiben** (sonst eindeutige Kopie per `SongLibraryManager::upsertPlaylist`).
- **Einstiegspunkte:** Direkt im 2-Fenster Playlist-Editor (`BandHelper Import...`) sowie unter `Setup ▾ → Backup & Show-Export → BandHelper Setlisten importieren (.json)...` (Live-Lock-geschützt).

## [2.3.0] – 2026-12-21
### BandHelper OSC-Fernsteuerung, Sender-IP-Filter, neues Setup-Menü & Doku-Update
- **BandHelper / Netzwerk OSC-Fernsteuerung (UDP-OSC 1.0, Standardport `9000`):**
  - Eingehender UDP-OSC-Empfänger (Unicast & Broadcast, `#bundle`-Support) parallel zu MIDI.
  - Songauswahl per Name (`/stageplayer/song`, `/stageplayer/song/name`, `/stageplayer/song/<Name>`) und optional per ID (`/stageplayer/song/id`, Int/Float oder `/stageplayer/song/<ID>`).
  - Transport-Steuerung über `/stageplayer/startstop` (inkl. 5-s-Doppeltrigger-Stopp) und `/stageplayer/havarie` bzw. `/stageplayer/havarie/mute` (250-ms-Prellschutz; `next`/`prev` werden bewusst ignoriert).
  - **Benannter Sender-IP-Filter:** 4 Geräte-Slots (`Name` + feste IP, z. B. `Wolfi`/`Jörg`/`Anton`/`Reserve`), `← Letzte IP`-Übernahme, Modi `Alle`, `Eingetragene` und `Nur <Name>`, Live-Filterwechsel ohne Socket-Abbruch, lokaler Selbsttest (`127.0.0.1`) immer erlaubt.
  - Neuer Dialog **`OSC-Fernsteuerung (BandHelper)...`** mit Dry-Run-Monitor, `Test-Paket senden`, `Befehl kopieren` und farbcodiertem Live-OSC-In-Log (letzte 64 Pakete).
- **Neu strukturiertes `Setup ▾`-Menü:**
  - Übersichtlich in Kategorien gegliedert: `Audio & Hardware`, `Fernsteuerung (MIDI / OSC)` (inkl. 2-Klick-OSC-Sender-Filter auch im Live-Lock), `Bühnentechnik (WING / StageLight)`, `Sicherheit, Redundanz & Diagnose`, `Backup & Show-Export` sowie `Ansicht & Design`.
- **Geister-ID-Fix (`SongLoader::parseFolderName`):**
  - Führende Ziffern in Ordnernamen zählen nur noch bei explizitem Trenner (`_`, `.` ohne Ziffer danach, ` - `) als Song-ID — Titel wie `9 to 5` oder `1000 Träume weit` erhalten keine falsche automatische ID mehr.
- **Aktualisierte Dokumentation:** `docs/StagePlayerPro_Handbuch.html`, `docs/SCHNELLSTART.md` und `README.md` vollständig auf Stand `v2.3.0` (inkl. WING Mikrofon Ansage-Boost, StageRec ASIO-Bridge, BandHelper OSC & neuem Setup-Menü).

## [2.2.0] – 2026-12-19
### Behringer WING Mikrofon Ansage-Boost & Multi-Plattform-Update
- **Automatischer & manueller Ansage-Boost (`/ch/<1..40>/fdr`):**
  - Bis zu **4 Kanäle frei wählbar** (`Aus` oder `CH 1..40`), mit gemeinsamem Boost-Wert (`0.5–10.0 dB`) und **`Kanäle laden`**-Scanner (`/ch/<n>/$name` + Fallback `/ch/<n>/name`).
  - **Relativer Fader-Boost:** Liest vor dem Umschalten die aktuellen Fader-Werte aus und zieht beim Zurückschalten exakt die angewendete Differenz wieder ab (FOH-Korrekturen während der Ansage bleiben erhalten).
  - **Automatische Transport-Umschaltung:** Senkt bei **Song-Start** sofort auf Normal-Pegel ab und hebt nach **Song-Ende / Stopp** (`500 ms` Sicherheitsverzögerung) auf Ansage-Pegel an.
  - **Optische Kontrolle & manueller Override:** Eigener Status-Button in der oberen Hauptleiste (`MIC: AUS` / `MIC NORMAL` / `ANSAGE +X.X dB` / `MIC: WING-FEHLER!`), jederzeit manuell umschaltbar (auch bei aktivem **Live-Lock**), inkl. Rechtsklick-Menü (`Automatik`, `Status Reset ohne Fader-Bewegung`, `WING Einstellungen`).
  - **Web-Remote Integration:** Live-Status- & Umschalt-Button direkt unter `START`/`STOPP` auf Tablet & Smartphone.
- **Hardware-Profile & Persistenz:** Einstellungen (`wingMicBoostAutoEnabled`, `wingMicBoostDb`, `wingMicBoostChannels`) lokal in `config.json` und pro Hardware-Profil gesichert.
- **Plattform-Updates:** Linux- (`ALSA`/`JACK`, POSIX Shared-Memory) und macOS-Unterstützung (`StagePlayerPro.app` + automatischer GitHub-Release-Build).

## [2.0.0] – 2026-12-14
### Release-Bereitschaft & Feinschliff
- Offizieller Produktiv-Release (`v2.0.0`) von **StagePlayer Pro**.
- Einheitliches **StageAudio**-Pro-Icon (Gold/Amber-Badge, `.ico` / `.png`) für Windows Explorer, Taskleiste, Startmenü und Installer.
- Neuer Menüpunkt **`Setup ▾ → Über StagePlayer Pro...`** mit Anzeige von Version, Hersteller und Build-Datum.
- **Verbesserte Licht-Cue-Bedienung (`TimelineWaveformComponent`):**
  - `Cue setzen` und Rechtsklick auf die Licht-Spur zeigen bei aktivem **Live-Lock** oder fehlender **StageLight-Verbindung** jetzt eine klare Hinweismeldung statt still abzubrechen.
  - Bestehende Licht-Cues lassen sich im Offline-Kontextmenü weiterhin auf den nächsten Beat einrasten oder löschen; zudem ist der DMXC3-MIDI-Import direkt im Kontextmenü erreichbar.
- Windows-Installer (`StagePlayerPro_Setup_v2.0.0.exe`) und portables Release-Paket (`StagePlayerPro_v2.0.0_Windows_Portable.zip`).
- Deutsche Schnellstart-Anleitung unter `docs/SCHNELLSTART.md` (ergänzend zu `docs/WING_Rack_Einrichtung_Anleitung.pdf`).

### Pro-Funktionsumfang (Basis v2.0)
- **StageLight WebSocket-Bridge (`ws://<host>:8090/ws/stageplayer`):** Transport-Sync, driftfreier Beat-Sync, Szenen-Trigger mit einstellbarem Latenz-Vorlauf (`stageLightLeadMs`) und Live-Szenenbibliothek.
- **Click-Track Beat-Analyse (`beats.json`):** Einzel- und Batch-Analyse der Click-Spur inkl. lokalem Tempo pro Beat und „Takt 1 verschieben“.
- **Licht-Timeline & Live-Record (`lights.json`):** Drag mit Beat-Snap, Kopieren (`Strg + Ziehen`), Seek-Rekonstruktion, DMXC3-MIDI-Importer und Repertoire-Check.
- **Behringer WING Rack Direct OSC (`wing.json`, UDP `2223`):** Auto-Discovery (`2222`), FX-Slot-Scanner, automatische Delay-Tempo-Nachführung inkl. Medley-Hysterese, Mutegroups (`MG1`/`MG2`), relativer `+4 dB` Hall/Delay-Boost (`Bus 14`/`15`) und `fx.mid`-Import.
- Vollständige Audio-, MIDI-, Playlist-, Web-Remote- und Redundanz-Basis von StagePlayer.
