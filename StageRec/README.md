# StageRec v1.0.0 — Multitrack-Recorder & Virtual Soundcheck Player

**StageRec** ist die 4. Anwendung der **StageAudio Suite** (Windows x64) für konfliktfreies Mehrspur-Recording parallel zu **StagePlayer Pro** sowie **Virtual Soundcheck (VSC)** direkt über das **Behringer WING Rack** (inkl. sicherheitsgeschützter OSC-Umschaltung MAIN ↔ ALT).

## Kernfunktionen

- **Konfliktfreie ASIO-Audio-Bridge:** StagePlayer Pro bleibt alleiniger ASIO-Owner für das Behringer WING Rack und übergibt bis zu 48 Eingangskanäle lock-frei per Shared Memory (`Local\StageAudio_RecTap_v1`) inklusive Transport-/Song-Metadaten an StageRec — plus optionaler **Direct-ASIO-Modus** für eigenständige Aufnahmen und VSC.
- **Vorkonfigurierter Sound Celebration WING-Plan (19 Spuren / 27 Kanäle):** Übernimmt direkt die komplette Belegung (Vocals, Keys, Gitarre/Helix, Drums, Backing Track, Bass & Main 1) und schließt Klick, Havarie, externen Zuspieler und Focusrite-Backup sauber aus. Alle Spuren, Kanalnummern und Ziele sind frei editierbar und als **Profile** speicherbar.
- **3 Aufnahme-Modi:** *Dauerhaft (Show + automatische Song-Marker)*, *Song-Synchron mit StagePlayer Pro* (automatischer Ordner pro Song inkl. `_Take2`-Zählung, Pre-Roll & Post-Roll) und *Manuell*.
- **Wählbare Output-Formate:** WAV 24-Bit (Einzelspuren), WAV 16-Bit (Einzelspuren), FLAC 24-Bit (verlustfrei) und Poly-WAV 24-Bit RF64 (Multitrack-Datei).
- **Virtual Soundcheck Player:** Lädt jede Session inkl. Markern direkt, routet Spuren auf wählbare USB-Ausgänge (inkl. Backing & Bass über WING ALT), bietet Mute/Solo/Gain, Timeline-Scrubbing, Song-Marker-Sprünge und A–B-Loop.
- **WING MAIN/ALT Sicherheits-Automatik:** Schaltet bei Bestätigung WING-Kanäle per OSC (`/ch/{n}/in/set/altsrc`) auf ALT um, zeigt ein rotes Live-Warnbanner und fällt automatisch auf **MAIN (LIVE)** zurück, sobald StagePlayer Pro startet, Live-Lock aktiviert wird, das VSC-Timeout abläuft oder StageRec beendet wird.

## Dokumentation

Das ausführliche Handbuch liegt unter [docs/StageRec_Handbuch.html](docs/StageRec_Handbuch.html) (auch im Programm über `Handbuch` oder im Startmenü).
