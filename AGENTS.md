# AGENTS.md — StageAudio-Suite & StageBook

Dieses Dokument fasst die Projektstruktur, den Tech-Stack, zentrale Architektur-Entscheidungen und die Build-/Test-Schritte der **StageAudio-Suite** (insbesondere des neuen Flutter-Moduls **StageBook**) für die Weiterentwicklung auf **macOS / iPadOS** zusammen.

---

## 1. Monorepo-Überblick (`StageAudio-Suite`)

| Modul | Tech-Stack | Aufgabenbereich |
| :--- | :--- | :--- |
| **`StagePlayerPro`** | C++20 / JUCE 8 (Win, Linux, macOS) | Mehrspur-Audio- & MIDI-Live-Player, OSC-Remote (`:9000`), HTTP/WebSocket-Remote (`:8080`), Behringer WING Direct-OSC (`:2223`), Master/Backup (`:45454`) |
| **`StageRec`** | C++20 / JUCE 8 | 27-Kanal Multitrack-Recorder (WAV/FLAC/Poly-WAV RF64) & Virtual Soundcheck |
| **`StageLight`** | C++20 / JUCE 8 | Headless FX5 USB-DMX Lichtcontroller, Web-UI & WebSocket-Bridge (`:8090`) |
| **`StageSync`** | C++20 / JUCE 8 | 3-2-1 Backup- & Sync-Werkzeug (NTFS-Snapshots, Offline USB-Sync) |
| **`WaveDeck`** | .NET 8 WPF (Win) / C++20 JUCE 8 (Linux) | Pausen- & Zuspiel-Mediaplayer inkl. QR-Remote (`:18401`) & StageLight-Bridge |
| **`StageBook`** | **Flutter / Dart** (iPadOS, macOS, Win, Android) | **Offline-fähiger BandHelper-Ersatz** für 5 Bandmitglieder mit direkter 2-Wege-`StagePlayer Pro`-Kopplung |

### Netzwerk-Ports im Bühnen-WLAN

- **UDP `:9000`** — `StagePlayer Pro` OSC-Eingang (`/stageplayer/song`, `/stageplayer/startstop`, `/stageplayer/havarie`)
- **HTTP/WS `:8080`** — `StagePlayer Pro` Live-Status (`/api/state`) & 25-Hz-Telemetrie (`/ws`)
- **UDP `:45460`** — `StageBook` Master/Slave LAN-Broadcast (Songwechsel im Bühnen-WLAN)
- **WS `:8090`** — `StageLight` Bridge
- **OSC `:2223`** — Behringer WING Rack Direct-OSC
- **HTTP `:18401`** — `WaveDeck` QR-Remote

---

## 2. StageBook — Tech-Stack & Projektstruktur

- **Framework:** Flutter (`stable`, geprüft mit `3.50.4`), Dart SDK `^3.14.4`
- **Plattformen:** `ios/` (iPadOS, primär 5× iPad), `macos/` (Pflege & Test), `windows/` (Pflege & Test), `android/` (Backup-Tablets)
- **Wichtige Abhängigkeiten (`StageBook/pubspec.yaml`):**
  - `material_ui`, `cupertino_icons`
  - `pdfrx` (`^3.8.2`) — PDF-Rendering
  - `file_picker` (`^13.6.3`) — Datei-/Ordnerauswahl für Import & Dokumente
  - `web_socket_channel` (`^3.0.3`) & `http` (`^1.7.0`) — `StagePlayer Pro` Kopplung
  - `path_provider`, `path`, `crypto` (SHA-256 Deduplizierung), `uuid`
  - `ffi` (`^2.2.0`) — bisher für Windows WinMM MIDI-In

```text
StageBook/
├── docs/KONZEPT.md                         # Fach- & Architekturkonzept inkl. Backup-Analyse
├── lib/
│   ├── main.dart                           # Einstiegspunkt, StageBookApp + IpadPreviewFrame
│   ├── models/stagebook_models.dart        # Datenmodelle (BandUser, Song, Setlist, DocumentAsset,
│   │                                       # MidiPreset, MidiCommandStep, UserSongSettings, AppSettings)
│   ├── data/stagebook_repository.dart      # Atomare JSON-Persistenz + SHA-256 Asset-Speicher
│   ├── services/
│   │   ├── bandhelper_importer.dart        # Import von BandHelper-JSON + optional songs_*.txt TSV
│   │   └── midi_input_service.dart         # MIDI-In Listener & MIDI Learn (aktuell WinMM via dart:ffi)
│   ├── network/
│   │   ├── osc_encoder.dart                # OSC 1.0 Encoder (4-Byte-Alignment)
│   │   ├── stageplayer_client.dart         # UDP-OSC :9000 + HTTP /api/state & WS :8080
│   │   └── stage_lan_broadcast.dart        # UDP :45460 Master/Slave Broadcast mit Master-Epoche
│   ├── utils/
│   │   ├── rich_lyrics_parser.dart         # HTML-Lyrics Parser + WYSIWYG StyledLyricsController
│   │   ├── setlist_timing.dart             # Set-/Setlist-Restlaufzeit & Set-Dauer (Fallback 3:15)
│   │   └── setlist_editor_logic.dart       # Reine Reorder-, Batch-, Warnungs-, Board- & Klon-Logik
│   └── ui/
│       ├── theme/stage_theme.dart          # Dunkles Bühnen-Theme, singerColorFor(), guitarColorFor()
│       ├── screens/live_stage_screen.dart  # Hauptbildschirm (Top-Bar, Splitter, Viewer, Statusleiste)
│       ├── widgets/
│       │   ├── setlist_sidebar.dart        # Stufenlos skalierbare Live-Setlist (155–380 px)
│       │   ├── setlist_board_view.dart     # Mehrspaltige Board-Ansicht (1–4 Spalten) + Drag & Drop
│       │   ├── document_sheet_viewer.dart  # PDF/Bild/TXT-Viewer mit schwebenden Pills
│       │   ├── drummer_reflow_viewer.dart  # Barriereoptimierter Reflow-Text-Viewer + SP-Sync Scroll
│       │   └── ipad_preview_frame.dart     # 10" iPad-Simulation (1080×810 / 810×1080)
│       └── dialogs/                        # Kataloge, Editoren, BandHelper-Import, Settings
└── test/                                   # 35 Unit- & Widget-Tests (alle grün)
    ├── bandhelper_importer_test.dart
    ├── lan_broadcast_test.dart
    ├── midi_sidebar_trigger_test.dart
    ├── osc_encoder_test.dart
    ├── rich_lyrics_parser_test.dart
    ├── setlist_editor_logic_test.dart
    ├── setlist_timing_test.dart
    ├── singer_color_test.dart
    ├── stageplayer_client_test.dart
    └── widget_test.dart
```

---

## 3. Wichtige Architektur- & Fach-Entscheidungen

### Benutzer & Daten-Trennung
- **5 Bandmitglieder (alle Admin):** `Bianca`, `Fuegi` (Drummer Jörg), `Kessy`, `toni`, `Wolfi`.
- **Gemeinsame Daten vs. persönliche Daten:** `Song`, `Setlist` und `DocumentAsset` sind gemeinsam; persönliche Texte, Notizen, Zoom/Kontrast, Autoscroll-Modus, Dokumentauswahl und sichtbare Setlist-Zeilenfelder sind strikt pro Benutzer getrennt (`UserSongSettings`, `AppSettings.userSetlistFields`).
- **Strikte Dokument-Zuweisung:** `DocumentAsset.appliesToUser()` liefert bei leerer Benutzerliste bewusst `false` — ein Dokument wird nur den explizit zugewiesenen Musikern angezeigt.
- **Setlist-Felder pro User:** Standardmäßig ist `Gitarre` nur für `toni` und `Keys` nur für `Wolfi` aktiviert (im Setup umschaltbar). Die aktive Benutzerauswahl befindet sich ebenfalls im Setup.

### BandHelper-Import
- Importiert Projekt-JSON (z. B. `Sound Celebration 1.json`) + optional `songs_*.txt` (TSV) und den lokalen Dokumenten-Ordner (im Backup 529 Dateien: PDF/JPG/JPEG/TXT).
- `personal_lyrics_<User>` wird **mit HTML-Formatierung** pro User übernommen (z. B. `Fuegi`, `Wolfi`).
- Notizen/`Notiz` → strikt `toni`; `lyrics`/`chords` → strikt `Fuegi`.
- MIDI-Bank/Program-Befehle werden zu **einem** Schritt (`bankMsb` / `bankLsb` / `number`) zusammengefasst (mit automatischer `40 ms`-Pause vor nachfolgenden CC-Befehlen).
- OSC-Befehle `/stageplayer/song` werden direkt an den Song geknüpft.
- `normalizeDocumentKey()` bereinigt Leerzeichen vor `.` / `_` / `-` (z. B. `Narcotic .pdf`).
- Set-Trenner (`-` → `Set N`, `~` → `Pause`) und Favoriten (`favorite == '1'`) werden mit importiert.

### StagePlayer Pro & Bühnen-WLAN
- **Keine Änderungen an `StagePlayerPro` nötig.**
- `StagePlayerClient` sendet OSC per UDP `:9000` und liest Zustand/Telemetrie per `GET /api/state` & `WS /ws` auf `:8080`.
- **Havarie-Erkennung:** Der `havarie`-Track gilt als **aktiv**, sobald `muted == false` ist (im UI großer roter `HAVARIE EIN`-Button).
- **Master/Slave:** Umschaltbar über den Header-Button, mit Epochenschutz (`masterEpoch`) und persistentem Startmodus (`AppSettings.startAsMaster`). Nur der Master sendet OSC & LAN-Songwechsel.

### UI- & Setlist-Ergonomie
- **Maximierter Text-/PDF-Bereich:** Einzeilige Top-Bar (großer Setlist-Toggle, Song-Titel **+ Interpret** neben Sänger-Farbpunkt, Master/Slave, kompakter SP-Status, große `START`/`STOP`- und `HAVARIE`-Buttons, alle 4 Kataloge im `⋮`-Menü).
- **Live-Setlist-Sidebar:** Stufenlos in der Breite verstellbar (`155–380 px`), proportionale Skalierung, Favoriten-Schnellauswahl, einheitliche Zeilenhöhe (mit/ohne Sänger), **set-weise Nummerierung ab `1.`**, feine helle Trennlinien (`Color(0x45E2E8F0)`), Set-Header mit Dauer (Standard-Fallback **`3:15` = `195 s`**, im Setup konfigurierbar), optionaler Auto-Toggle über StagePlayer-Play und MIDI-In.
- **Farbcodierung:**
  - Sänger: `Frau`/`Bianca`/`Kessy` (Pink), `Toni` (Sky), `Jörg`/`Fuegi` (Amber), `Wolfi` (Grün), `Frank` (Violett), `Instrumental` (Slate).
  - Gitarren: `Acoustik`/`Acoustic`/`Akustik`/`Akoustik` (Amber `#F59E0B`), `12er` (Orange `#FF7A1A`), `Tele` (Sky `#38BDF8`), `Strat` (Coral `#F87171`), `Cort` (Teal `#2DD4BF`), `Godin` (Violett `#C084FC`).
- **Setlist-Editor (`Liste` & `Board`):**
  - Großes Fenster mit Undo/Redo (`Strg/Cmd+Z`, `Strg+Y`), Suche (`Strg/Cmd+F`, `Enter` fügt 1. Treffer ein), ziehbarem Teiler, Mehrfachauswahl (`Auswahl` / `Shift`-Klick), Set-Import aus anderen Setlists, Ziel-Set, Filter **`Nur unverteilte`**, Duplikat-Badges (`2×`), Mini-Ansicht, Kompakt-Modus, Ziel-Dauer-Fortschrittsbalken (`AppSettings.targetSetDurationMin`, Standard `45 min`), Sänger-Verteilungsbalken und Planungshinweisen (`3+` gleiche Sänger, Gitarrenwechsel, fehlendes OSC).
  - **Board-Ansicht:** Alle Sets nebeneinander (1–4 Spalten) mit kompakten Song-Kacheln inkl. Drag & Drop innerhalb/zwischen Sets und direkt aus dem Song-Pool.
- **Kataloge & Sicherheit:** Kataloge (Songs, Setlists, MIDI/OSC, Dokumente) bleiben beim Bearbeiten geöffnet; alle Lösch-/Entfern-Aktionen verlangen eine Bestätigung.

### Datenhaltung & Datenschutz
- Laufzeitdaten liegen lokal unter `<appSupportDir>/StageBook/` (`stagebook_db.json`, `.bak.json`, content-addressed `assets/`).
- **Wichtig:** Echte BandHelper-Backups, Band-PDFs und `stagebook_db.json` gehören **niemals** ins Git-Repository (durch `.gitignore` ausgeschlossen).

---

## 4. Build- & Test-Anleitung

Alle Flutter-Befehle im Unterordner `StageBook/` ausführen:

```bash
cd StageBook
flutter pub get
flutter analyze      # Ziel: 0 errors, 0 warnings (info-Hinweise zu package:material_ui sind unkritisch)
flutter test         # Ziel: 35/35 Tests bestanden
```

### macOS (Pflege & Desktop-Test)

```bash
cd StageBook
flutter run -d macos
flutter build macos --release
```

### iPadOS / iPad-Simulator (Xcode, 0 € zum Evaluieren)

```bash
cd StageBook
open ios/Runner.xcworkspace
# oder direkt im Simulator / am angeschlossenen iPad:
flutter devices
flutter run -d <device-id>
```

### Android (Backup-Tablet)

```bash
cd StageBook
flutter build apk --release
```

### Windows (bisherige Entwicklungsumgebung)

```powershell
cd StageBook
$env:CMAKE_POLICY_VERSION_MINIMUM = '3.5'
flutter build windows --release
# Ergebnis: StageBook\build\windows\x64\runner\Release\stagebook.exe
```

---

## 5. Offene Punkte / Nächste Schritte auf dem Mac (Etappe 2)

1. **macOS- & iPadOS-Netzwerk-Berechtigungen prüfen:**
   - Für UDP-Broadcast (`:45460`), OSC (`:9000`) und WebSocket (`:8080`) in `macos/Runner/DebugProfile.entitlements` & `Release.entitlements` sicherstellen, dass `com.apple.security.network.client` und `com.apple.security.network.server` aktiv sind.
   - In `ios/Runner/Info.plist` `NSLocalNetworkUsageDescription` (und ggf. `NSBonjourServices`) für den lokalen Bühnen-WLAN-Zugriff unter iPadOS eintragen.
2. **Natives CoreMIDI / Bluetooth-MIDI (CME WIDI):**
   - `lib/services/midi_input_service.dart` nutzt aktuell Windows WinMM über `dart:ffi`. Auf macOS/iPadOS folgt ein nativer Swift-Platform-Channel mit `CoreMIDI` & `CoreBluetooth` (und auf Android Kotlin `android.media.midi`).
3. **Cloud-Sync (geplant):**
   - Verschlüsselter Delta-Sync (z. B. Supabase EU Frankfurt free-tier) für die 5 Bandmitglieder und ca. 135 MB Dokumente außerhalb der Bühne.
4. **Tests auf dem Mac beachten:**
   - `test/bandhelper_importer_test.dart` enthält einen Dry-Run-Test, der das lokale BandHelper-Backup überspringt oder nur bei Vorhandensein liest — bitte prüfen, falls ein Pfad Windows-spezifisch ist.
