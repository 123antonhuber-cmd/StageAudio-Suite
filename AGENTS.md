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
├── docs/
│   ├── KONZEPT.md                          # Fach- & Architekturkonzept inkl. Backup-Analyse
│   └── SUPABASE_SETUP.md                   # 5-Minuten-Einrichtungsanleitung (EU Frankfurt)
├── supabase/
│   └── schema.sql                          # Idempotentes PostgreSQL-Schema + RLS + Storage-Bucket
├── assets/images/
│   └── sound_celebration_logo.png          # Eingebundenes Sound-Celebration-Wasserzeichen (transparent PNG)
├── lib/
│   ├── main.dart                           # Einstiegspunkt, StageBookApp + IpadPreviewFrame (dynamische Themes)
│   ├── models/stagebook_models.dart        # Datenmodelle (BandUser, Song, Setlist, DocumentAsset, NamedColorOption,
│   │                                       # MidiDevice, MidiPreset, MidiCommandStep, UserSongSettings, ConflictCopy,
│   │                                       # CloudSyncConfig, VectorAnnotationItem, DocumentAnnotations, ScrollAnchor, AppSettings)
│   ├── data/stagebook_repository.dart      # Atomare JSON-Persistenz + SHA-256 Asset-Speicher + Papierkorb + Delta-Merge
│   ├── services/
│   │   ├── bandhelper_importer.dart        # Import von BandHelper-JSON + optional songs_*.txt TSV (inkl. Tags/Genre)
│   │   ├── cloud_sync_service.dart         # Supabase EU Frankfurt Delta-Sync, Fortschritt & Änderungsprotokoll
│   │   ├── local_backup_service.dart       # Pure-Dart ZIP (.stagebook) Komplett-Backup & Restore + App-Ordner-Backup
│   │   ├── midi_input_service.dart         # MIDI-In Listener & MIDI Learn (Sidebar + Blättern; CoreMIDI / WinMM)
│   │   └── midi_output_service.dart        # MIDI-Out (CoreMIDI/BLE-MIDI CME WIDI, MSB→LSB→PC, Aktiv/Passiv-Prüfung)
│   ├── network/
│   │   ├── osc_encoder.dart                # OSC 1.0 Encoder (4-Byte-Alignment)
│   │   ├── stageplayer_client.dart         # UDP-OSC :9000 + HTTP /api/state & WS :8080 (ohne Havarie)
│   │   ├── stage_lan_broadcast.dart        # UDP :45460 Master/Slave Broadcast (/24-Subnetz, Master-Epoche, LAN-Offer)
│   │   └── lan_setlist_sync.dart           # Offline-LAN-Setlist-Push (Token-geschützter HTTP-Server, SHA-256-Prüfung)
│   ├── utils/
│   │   ├── pin_security.dart               # SHA-256 4-stellige Benutzerwechsel-PIN & Offline-Wiederherstellung
│   │   ├── rich_lyrics_parser.dart         # HTML-Lyrics Parser + WYSIWYG StyledLyricsController
│   │   ├── scroll_anchor_logic.dart        # Stückweise lineare Text-Scroll-Anker & PDF-Seiten-Anker
│   │   ├── setlist_timing.dart             # Set-/Setlist-Restlaufzeit & Set-Dauer (Fallback 3:15)
│   │   ├── setlist_editor_logic.dart       # Reine Reorder-, Batch-, Warnungs-, Board- & Klon-Logik
│   │   └── sync_invite_code.dart           # Band-Einladungscode (URL/Anon-Key/Workspace, ohne Passwort)
│   └── ui/
│       ├── theme/stage_theme.dart          # 5 Farb-Themes (kompakte Dichte), StageParameterRegistry, Notiz-Paletten
│       ├── screens/live_stage_screen.dart  # Hauptbildschirm (2-zeiliger Header, Menü, Overlay-Drawer am iPhone, Fußzeile)
│       ├── widgets/
│       │   ├── setlist_sidebar.dart        # Stufenlos skalierbare Live-Setlist (155–380 px), 42px Suche/Setlist, Auto-Scroll
│       │   ├── setlist_board_view.dart     # Mehrspaltige Board-Ansicht (1–4 Spalten) + Drag & Drop
│       │   ├── document_sheet_viewer.dart  # PDF/Bild/TXT-Viewer + Vektor-Overlay + Anker + Notiz-Leiste + EmptySheetBackground
│       │   ├── drummer_reflow_viewer.dart  # Barriereoptimierter Reflow-Text-Viewer + SP-Sync/Anker + EmptySheetBackground
│       │   ├── vector_annotation_overlay.dart # Plattformübergreifende Stift-/Marker-/Radierer-/Text-Notizen (0..1 JSON)
│       │   ├── empty_sheet_background.dart # Wählbarer Hintergrund ohne Text/Dokument (inkl. SC-Logo)
│       │   └── ipad_preview_frame.dart     # 10" iPad-Simulation (nur Desktop; auf iOS/Android ausgeblendet)
│       └── dialogs/                        # LibraryHubDialog (4 Tabs), SettingsDialog (5 Tabs), Sync-Protokoll,
│                                           # Papierkorb & Konflikte, Scroll-Anker, Editoren, Backup/Import
└── test/                                   # 77 Unit- & Widget-Tests (alle grün)
    ├── bandhelper_importer_test.dart
    ├── cloud_sync_service_test.dart
    ├── etappe4_features_test.dart
    ├── lan_broadcast_test.dart
    ├── lan_setlist_sync_test.dart
    ├── local_backup_service_test.dart
    ├── midi_output_service_test.dart
    ├── midi_sidebar_trigger_test.dart
    ├── osc_encoder_test.dart
    ├── pin_security_test.dart
    ├── rich_lyrics_parser_test.dart
    ├── setlist_editor_logic_test.dart
    ├── setlist_timing_test.dart
    ├── singer_color_test.dart
    ├── stagebook_features_test.dart
    ├── stageplayer_client_test.dart
    └── widget_test.dart
```

---

## 3. Wichtige Architektur- & Fach-Entscheidungen

### Benutzer & Daten-Trennung
- **5 Bandmitglieder (alle Admin):** `Bianca`, `Fuegi` (Drummer Jörg), `Kessy`, `toni`, `Wolfi`.
- **Gemeinsame Daten vs. persönliche Daten:** `Song`, `Setlist` und `DocumentAsset` sind gemeinsam; persönliche Texte, Notizen, Zoom/Kontrast, Autoscroll-Modus, Dokumentauswahl, sichtbare Setlist-Zeilenfelder (`AppSettings.userSetlistFields`) sowie **SP-/MIDI-Sidebar-Auto-Toggle** (`userAutoSidebarOnStagePlayerPlay`, `userMidiSidebarToggle`) sind strikt pro Benutzer getrennt.
- **Strikte Dokument-Zuweisung:** `DocumentAsset.appliesToUser()` liefert bei leerer Benutzerliste bewusst `false` — ein Dokument wird nur den explizit zugewiesenen Musikern angezeigt.
- **Setlist-Felder pro User:** Standardmäßig ist `Gitarre` nur für `toni` und `Keys` nur für `Wolfi` aktiviert (im Setup umschaltbar, inkl. **`Genre`** aus BandHelper-Tags).
- **Benutzerwechsel-Schutz:** Im Setup geschützt durch Warn-Dialog + optionale **4-stellige PIN** (SHA-256) inkl. Offline-Wiederherstellung (8-stelliger Code `XXXX-XXXX` & Bühnen-Notfallphrase `PIN ZURÜCKSETZEN`).
- **Ansicht (PDF / Text):** Umschalter liegt im User-Setup (*Design & Anzeige*). Der aktive Benutzer steht fest und nicht abwählbar links in der Fußzeile.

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
- **Havarie-Funktion entfernt** (kein Havarie-Schalter mehr in StageBook).
- **Master/Slave:** Umschaltbar über den Header-Button, mit Epochenschutz (`masterEpoch`) und persistentem Startmodus (`AppSettings.startAsMaster`). Nur der Master sendet OSC & LAN-Songwechsel; Slaves zeigen **`SLAVE ← <Master-Name>`** mit Live-Punkt.
- **macOS & iPadOS Plattform-Support:** Entitlements (`network.client`, `network.server`, `files.user-selected.read-write`, `device.bluetooth`), `/24`-Subnetz-Broadcast, iOS `Info.plist` (`NSLocalNetworkUsageDescription`, `NSBonjourServices`, `NSBluetoothAlwaysUsageDescription`, `UIFileSharingEnabled`) und native `StageBookIosFileBridge` für Security-Scoped BandHelper-Ordner.

### MIDI / OSC & Hardware
- **Native CoreMIDI & Bluetooth-MIDI (CME WIDI):** Swift-Platform-Channel auf macOS (`MainFlutterWindow.swift`) und iPadOS (`AppDelegate.swift`) inkl. Hot-Plug, MIDI-In, MIDI-Out (`MIDISendEventList`) und BLE-MIDI-Pairing.
- **USB-MIDI-Vorbelegung:** Standardgeräte für `Wolfi` (**Keys (USB-MIDI)**, Ch 1) und `Fuegi` (**E-Drum (USB-MIDI)**, Ch 10) mit `portHint: ''` (alle Ports aktiv).
- **Aktiv/Passiv-Schalter & Quick-Status:** Top-Bar **`MIDI`**-Pill öffnet sofort aktive In-/Out-Ports & Aktiv/Passiv-Schalter; passive Geräte werden beim Senden übersprungen.
- **Einheitliche Geräteverwaltung nur im Katalog:** Doppelte Verwaltung aus *Setup → Parameter* entfernt; vollständige Inline-Verwaltung (**`Presets` | `Geräte`**) im MIDI-/OSC-Katalog inkl. Live-Ports, Port-Filter-Chips, Benutzerzuweisung und Bluetooth-MIDI.

### UI-, Design- & Setlist-Ergonomie
- **5 Farb-Themes (fest auf kompakte Dichte):** *Stage Dark*, *OLED Bühnen-Schwarz*, *Studio Warm*, *Midnight Indigo*, *Open-Air Tageslicht*.
- **Frei konfigurierbare Parameter:** *User*, *Sänger*, *Gitarren*, *Keys*, **Genre** (automatisch aus den 30 BandHelper-Tags / Schlagwörtern befüllt; im Song-Editor, Song-Katalog und als Setlist-Feld nutzbar).
- **Maximierter Text-/PDF-Bereich & klares Top-Bar-Menü:**
  - Setlist-Toggle, **Titel über Interpret** (große Schrift `19 pt` / `15.5 pt`), Master/Slave, MIDI-Status, SP-Status, `START`/`STOP` (nur Master) und **ein gemeinsamer `Menü`-Button** für *Bibliothek (4-Tab-`LibraryHubDialog`)*, *Setup (5-Tab-`SettingsDialog`)*, *Backup & Import* sowie (nur Desktop) die iPad-Vorschau.
  - Songs werden ausschließlich über **Menü → Katalog: Songs** bearbeitet (direkter Auto-Sprung & **`Aktiv`**-Markierung beim aktiven Setlist-Song).
  - **Responsives Layout:** iPhone (`< 650 px`) nutzt Overlay-Drawer, kompakte Top-Bar und Einzelansicht-Toggle im Dokumente-Katalog.
- **Hintergrund ohne Text/Dokument:** Wählbar zwischen *Bearbeiten wie bisher*, *Kein Hintergrund*, *StageBook-Logo (gedeckt)*, *Sound Celebration Logo (gedeckt)* und *Songtitel*.
- **Persönliche Notizen:** Globale Schriftgröße (`10–32 pt`), wählbares Farbschema (Standard: **`Global (Design)`** — passt sich dem aktiven Theme an) und **dynamische Höhe** ohne Abschneidung.
- **Live-Setlist-Sidebar:** Aufgeräumt (ohne Edit/+Setlist/Legende/+Song), stufenlos skalierbar (`155–380 px`), gleich hohe **`42 px`** Setlist-/Suche-Felder, Auto-Scroll zum aktiven Song, set-weise Nummerierung ab `1.`, Set-Header mit Dauer (Standard-Fallback **`3:15` = `195 s`**).
- **Setlist-Editor (`Liste` & `Board`):** Undo/Redo, Suche, Mehrfachauswahl, Set-Import, Filter `Nur unverteilte`, Duplikat-Badges (`2×`), Mini-Ansicht, Kompakt-Modus, Ziel-Dauer-Fortschrittsbalken (`targetSetDurationMin`, Standard `45 min`) und Planungshinweise (Stimmenverteilungs-Balken entfernt).
- **Lokales Komplett-Backup (`.stagebook`):** Pure-Dart-ZIP-Archiv (Store + CRC-32) inkl. Datenbank, Manifest und `assets/` unter **Setup → Backup & Import**, plus **„Im App-Ordner sichern“** (`StageBook_Backups/`, direkt in der iPad-Dateien-App sichtbar).

### Datenhaltung & Datenschutz
- Laufzeitdaten liegen lokal unter `<appSupportDir>/StageBook/` (`stagebook_db.json`, `.bak.json`, content-addressed `assets/`).
- **Wichtig:** Echte BandHelper-Backups, Band-PDFs, `*.stagebook`-Backup-Archive, `stagebook_db.json`, `cloud_sync_session.json` und `cloud_sync_log.json` gehören **niemals** ins Git-Repository (durch `.gitignore` ausgeschlossen). Einzige Ausnahme unter `StageBook/assets/` ist das eingebundene App-Wasserzeichen `StageBook/assets/images/sound_celebration_logo.png`.

---

## 4. Build- & Test-Anleitung

Alle Flutter-Befehle im Unterordner `StageBook/` ausführen:

```bash
cd StageBook
flutter pub get
flutter analyze --no-fatal-infos # Ziel: 0 errors, 0 warnings (info-Hinweise zu package:material_ui sind unkritisch)
flutter test                      # Ziel: 77/77 Tests bestanden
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

## 5. Status & Optionale Nächste Schritte

- **Erledigt auf dem Mac (Etappe 2–4):**
  - **Etappe 2:** macOS- & iPadOS-Netzwerk-/Sandbox-Berechtigungen, `/24`-Subnetz-Broadcast, `StageBookIosFileBridge`, natives `CoreMIDI` & Bluetooth-MIDI (CME WIDI), USB-MIDI-Defaults, Aktiv/Passiv-Geräte, lokales `.stagebook`-Komplett-Backup + App-Ordner-Backup, 5 Themes, Genre-Feld, Benutzerwechsel-PIN, iPhone-Layout.
  - **Etappe 3:** Offline-First Cloud-Sync (Supabase EU Frankfurt, RLS, SHA-256-Deduplizierung, Konfliktkopien), Live-Fortschrittsbalken & persistentes Änderungsprotokoll (`cloud_sync_log.json`), Band-Einladungscode (`STAGEBOOK-SYNC:v1:...`), Offline-LAN-Setlist-Push (Token-HTTP + SHA-256-Prüfung) sowie 30-Tage-Papierkorb-Wiederherstellung.
  - **Etappe 4:** Plattformübergreifende PDF-/Bild-Vektor-Notizen (`0.0..1.0` JSON, Stift/Marker/Radierer/Text/Undo/Redo), pro-User MIDI-/Pedal-Blättern (MIDI Learn + Bluetooth-Pedaltasten), 1-Tipp „MIDI erneut senden“ (`[↻]`) und AutoScroll-Anker (Text-Interpolation & PDF-Seiten-Anker).
- **Optionale nächste Schritte:**
  1. **TestFlight / Apple Developer Program (99 $/Jahr):** Kabellose Verteilung & Updates auf allen 5 Band-iPads ohne 7-Tage-Ablauf.
  2. **Android-MIDI-Bridge:** Kotlin `android.media.midi` für Backup-Tablets.
  3. **Praxistests:** Cloud-Sync Mac ↔ iPad, WLAN-Setlist-Push, USB-/BLE-MIDI & `StagePlayer Pro` im Proberaum.
