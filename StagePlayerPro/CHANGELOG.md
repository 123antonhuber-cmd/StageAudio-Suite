# Changelog — StagePlayer Pro

Alle relevanten Änderungen für die Produktiv-Veröffentlichung von **StagePlayer Pro**.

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
