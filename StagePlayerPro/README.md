# StagePlayer Pro v2.5.0 — Multi-Track Live Audio, MIDI, OSC, Licht & WING Player

Bühnentaugliche Live-Zentrale für **Windows, Linux und macOS** (C++20 / JUCE 8.0.6) für sample-genaues Mehrspur-Audio, Mehrspur-MIDI, **BandHelper OSC-Fernsteuerung (`UDP :9000`)**, integrierte **StageLight DMX-Bridge**, **StageRec ASIO-Bridge**, automatische **Click-Beat-Analyse** und direkte **Behringer WING Rack OSC-Steuerung** — inklusive Tablet-Web-Remote (`:8080`) und Master/Backup-Redundanz (`:45454`).

---

## Funktionsumfang im Überblick

- **Echtzeit-Audio & MIDI:** 100 % echtzeitsicherer Callback (RCU-Pointer-Swap, keine Locks/Allokationen), ASIO & WASAPI, bis zu 24 Audiospuren / 12 MIDI-Spuren / 64 Ausgänge, Output Soft-Limiter (`-0,8` bis `-0,1 dBFS`), phasenstarrer WSOLA Time-Stretcher (`50–150 %`) inkl. spezieller Transienten-Grains für die Click-Spur, LRU-RAM-Cache & Batch-Preloader.
- **Hardware-Profile & StageRec Audio-Bridge:** Komplette Geräte-Presets (`Live – WING` / `Zuhause – XR18`) mit Auto-Erkennung & Schreibschutz sowie optionaler **StageRec Audio-Bridge (ASIO-Tap 1–48)** via Shared Memory.
- **Bühnen-Schutz:** Einheitlicher 5-Sekunden-Doppeltrigger-Stopp (250 ms Prellschutz), Pro-Song-Wechselmodi (`Sofort`, `nach Stopp (Queue)`, `Im Lauf gesperrt`), `Live-Lock`, Show-Integrity-Check, 1-kHz-Pilotton-Bühnentest, Hardware-Watchdog, MMCSS Pro Audio und asynchrones Blackbox-Log.
- **BandHelper MIDI, OSC-Fernsteuerung (`UDP :9000`) & Setlisten-Import (`.json`):** Direkter Import von BandHelper-Setlisten inkl. Runden/Sets, Pausen, OSC-/Namens-Matching und Live-Vorschau; Songauswahl per Name oder ID, Transport (`/stageplayer/startstop`, `/stageplayer/havarie`), benannter Sender-IP-Filter (4 Geräte-Slots, 2-Klick-Schnellwechsel im Setup-Menü) gegen doppelte Live-Sharing-Trigger, Geister-ID-Fix sowie klassische MIDI Bank+PC-Adressierung (`>128` Songs: `MSB CC#0 + LSB CC#32 + PC`) und 2-Fenster Drag-&-Drop-Playlist-Editor mit Runden-Markern.
- **StageLight WebSocket-Bridge (`:8090`):** Driftfreier Beat-Sync aus `beats.json`, visuelle Licht-Timeline (`lights.json`) mit Live-Record, Beat-Snap, Offline-Szenen-Cache (`stagelight_scenes_cache.json`), optionalem StageLight-Autostart, DMXC3-MIDI-Import und Repertoire-Check.
- **Behringer WING Rack Direct OSC (`:2223`):** Auto-Discovery (`UDP 2222`), FX-Slot-Scanner (`/fx/1..16/mdl`), Delay-Tempo inkl. Medley-Hysterese (`>= 2 BPM` über `2 Beats`), Mutegroups (`MG1`/`MG2`), relativer `+4 dB` Boost (`Bus 14+15`), `fx.mid`-Import (`wing.json`) sowie automatischer & manueller **Mikrofon Ansage-Boost** (bis zu 4 Kanäle frei wählbar, gemeinsamer dB-Wert, optische Status-Kontrolle in Desktop & Web-Remote).
- **Web-Remote (`:8080`) & Redundanz (`:45454`):** QR-Code für Tablets/Handys, 25-Hz-Meter, 2-Tap-Stopp, Song-Mix, Ansage-Boost-Umschaltung, Master/Backup-LAN-Failover mit Split-Brain-Schutz und `1 kHz`-Life-Sign.

---

## Dokumentation
- **Vollständiges Handbuch:** [docs/StagePlayerPro_Handbuch.html](docs/StagePlayerPro_Handbuch.html) (im Programm direkt über `Setup ▾ → Handbuch öffnen...` aufrufbar)
- **Schnellstart:** [docs/SCHNELLSTART.md](docs/SCHNELLSTART.md)
- **Behringer WING Einrichtung:** [docs/WING_Rack_Einrichtung_Anleitung.pdf](docs/WING_Rack_Einrichtung_Anleitung.pdf)

---

## Bauen & Testen (Windows / MSVC 2022)

```powershell
cmake -S . -B build
cmake --build build --config Release --target StagePlayerPro StagePlayerProTests --parallel
.\build\StagePlayerProTests_artefacts\Release\StagePlayerProTests.exe
```

> **Hinweis:** Nach Änderungen an `.h`-Dateien vor dem Build alle Nicht-`juce_*.obj`-Dateien in `build\StagePlayerPro.dir\Release\` und `build\StagePlayerProTests.dir\Release\` bereinigen (oder `scripts\build_release_suite.ps1 -CleanObjs` verwenden).
