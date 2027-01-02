# Changelog — WaveDeck

## v1.5.0 (2027-01-02)
- **USB-Stick-Manager-Leiste (Linux & Windows)**:
  - Automatische Erkennung angeschlossener USB-Sticks mit Track-/Playlist-Zähler und konfigurierbaren **Tanzgruppen-Namen / Aliassen**.
  - Warnung vor dem Abziehen, wenn noch ungesicherte Tracks vom Stick in der Playlist liegen.
  - **Sicher lokal kopieren & in Playlist übernehmen**: Hintergrund-Kopie nach `UsbCache` mit erhaltener Ordnerstruktur; bereits vorhandene Playlist-Einträge werden auf die lokale Kopie umgebogen (Cue-Punkte bleiben erhalten), fehlende Tracks werden angehängt.
  - **Sicher auswerfen** inkl. Option *Erst lokal kopieren & auswerfen*.
- **WaveDeck Linux Playlist-Bearbeitung & Drag-and-Drop**:
  - Komfortable Playlist-Bearbeitung und Drag-and-Drop-Reihenfolge unter Linux (Parität zu Windows v1.4.0).
- **Tests & Stabilität**:
  - Destruktor-Fix für `UsbStickBarComponent`, saubere UTF-8-Hex-Escapes in C++ sowie `System.IO`- und JSON-Roundtrip-Fixes in `WaveDeckTests`.

## v1.4.0 (2026-12-29)
- **Komfortable Playlist-Bearbeitung (Windows WPF)**:
  - Deutlicher **6-Punkt-Drag-Handle** in eigener `⇅`-Spalte inklusive Hover-Highlight und direkter Reaktion (`2 px`-Schwelle am Griff).
  - Hochkontrastige **Positionsmarkierung** beim Drag & Drop (Glow-Band, Akzentbalken, heller Kern, runder Pfeil-Marker links und Live-Zielpositions-Pill rechts: `→ Pos. #N`, `N Tracks → Pos. #N`, `Aktuelle Position` oder `+ Einfügen bei Pos. #N`).
  - `IsDragging`-Zeilenhervorhebung, **Multi-Track-Drag-&-Drop** (zusammenhängend & nicht zusammenhängend), **Auto-Scroll** beim Ziehen an den oberen/unteren Listenrand.
  - **Toolbar-Buttons** (`▲`/`▼`), **Tastaturkürzel** (`Alt+↑`, `Alt+↓`, `Alt+Pos1`, `Alt+Ende`) und erweitertes **Rechtsklick-Menü** (*Als Nächstes einreihen*, *Nach oben*, *Nach unten*, *An den Anfang*, *Ans Ende*).
- **Rechtsklick-Menüs im Dark-Theme**:
  - Eigene `ControlTemplate`s für `ContextMenu`, `MenuItem` und `MenuItem.SeparatorStyleKey` in `App.xaml` (`OverridesDefaultStyle="True"`) entfernen den weißen Aero2-Balken und helle Trennlinien in allen Rechtsklick-Menüs; Häkchen-Spalte nur noch bei `IsCheckable`/`IsChecked`.
- **Tests (`WaveDeckTests`)**:
  - Neue Unit-Tests für `PlaylistReorderHelper` sowie STA-Test für die überschriebenen `App.xaml`-Kontextmenü-, Menüeintrags- und Separator-Styles.

## v1.3.0 (2026-12-23)
- **WaveDeck Linux Vollausbau (Windows-Parität)**:
  - **UI & Mojibake-Fix**: Alle nicht-ASCII-Strings UTF-8-sicher über `u8(...)`, gestochen scharfe JUCE-Vektor-Icons statt Linux-Emoji-Glyphen, dediziertes Stereo-`VuMeterComponent` (keine Header-Überlappung mehr!).
  - **12 Farbthemes**: 6 Studio- + 6 Neon-Glow-Designs (`WaveDeckLookAndFeel` + `ThemePalette`), live im Header umschaltbar.
  - **Interaktive Wellenform & Multi-Cue**: Zoom (`1x–32x` per Mausrad/Slider), Zeitlineal, Übersichts-Minimap, farbige Cue-Marker, Linksklick = Seek, Rechtsklick = Cue setzen, Cue-Navigation (`+ Cue (C)`, `Vorh. Cue`, `Nächst. Cue`, `Start (G)`).
  - **Studio-Mixer / DSP-Rack (einklappbar)**: Schaltbare Gain (`-18..+12 dB`), Moderation-Ducking (`-36..0 dB`), Stereo-Pan und 5-Band-Equalizer (`60 Hz–14 kHz` inkl. Presets *Flat / Bass / Sprache / Warm*).
  - **3 Browser-Fenster**: 2 Audio-Dateibrowser + Playlist-Browser (`.m3u`, `.m3u8`, `.pls`) mit Schnellauswahl, Suchfilter & *Hier speichern*.
  - **Abdockbares Touch-Dock (`TransportDockWindow`)**: Frei skalierbar, optional *Topmost*, voll konfigurierbares `Felder`-Menü mit 1-Klick-Presets (*Live Touch*, *4 Kacheln*, *Alle Felder*), Spaltenwahl (`Auto / 1 / 2 / 3 / 4 / 6`) und gleich großen Touch-Kacheln.
  - **Tablet-Remote QR-Code-Dialog**: Integrierter ISO/IEC-18004-QR-Generator (aus StageLight wiederverwendet) + erweiterte Cue-/Steuerungs-API in `RemoteServer`.
  - **Tastaturkürzel**: `Leertaste`, `←/→`, `C`, `G`, `F`, `X`, `D`, `M`.

## v1.2.0 (2026-12-23)
- **Web-Remote: Ausklappbarer Bereich „☀ PAUSE / SET ENDE“**:
  - Direkt unter `PLAY` in der Tablet Web-Remote (`:18401` / `:18402`) ausklappbar (Klappzustand wird in `localStorage` gespeichert).
  - Enthält StageLight-Status-LED, die großen Touch-Buttons **`☀ PAUSE ENDE`** (`/api/stagelight/pause-end`) und **`🎵 SET ENDE`** (`/api/stagelight/set-end`), wählbare Übergangszeit (`2s–10s` via `/api/stagelight/transition?seconds=...`) sowie Status-/Szenenanzeige.
- **Nativer Linux-Port (`WaveDeck/linux/`, C++20 / JUCE 8)**:
  - Native ALSA/JACK Audio-Engine für WAV, FLAC, OGG, MP3 und AIFF mit Dual-Deck Equal-Power-Crossfade, Fade-In/Fade-Out, Moderation-Ducking und Peak-VU.
  - Vollständige StageLight HTTP-Bridge (`:8090`) inkl. `PAUSE ENDE` / `SET ENDE`, Szenen-Abruf & Konfigurationsdatei (`~/.config/WaveDeck/settings.json`).
  - Integrierte Tablet Web-Remote (`:18401` inkl. ausklappbarem `PAUSE / SET ENDE`-Bereich) & `WaveDeckLinuxTests`.
  - Paketiert im Linux-Release-Skript (`WaveDeck-v1.2.0-linux-*.tar.gz` + `StageAudio-Suite-linux-*.tar.gz`).

## v1.1.0 (2026-12-21)
- **Vollintegration in die StageAudio Suite**: WaveDeck ist nun Teil des Monorepos inkl. Inno Setup 6 Installer, Portable-ZIP, Unit-Tests (`WaveDeckTests`) und GitHub Actions CI.
- **StageLight HTTP-Bridge (`:8090`)**:
  - Verbindungsprüfung (`GET /api/status`) mit automatischer Status-LED in der Transportleiste.
  - Dynamischer Szenen-Abruf (`GET /api/scenes`) für frei wählbare Ziel-Szenen.
  - Synchroner Show-Übergang **`PAUSE ENDE`**: Audio Fade-Out + gleichzeitig StageLight-Szene einblenden (Standard: `dmxc3_21_song_setstart` / *„21 Song Setstart“*).
  - Synchroner Show-Übergang **`SET ENDE`**: StageLight-Pausenszene einblenden (Standard: `dmxc3_20_song_setpause` / *„20 Song Setpause“*) + gleichzeitig Audio Fade-In (aktueller pausierter Track oder nächster/erster Track).
  - Gemeinsame, konfigurierbare Übergangszeit (`0,5 s` – `20,0 s`, Standard `4,0 s`) für Audio und Licht.
- **AudioEngine**: Neue Methoden `LoadTrackWithFadeIn`, `PlayWithFadeIn` und `IsFadingIn` mit Equal-Power-Kurve.
- **Gestochen scharfe ClearType-Darstellung**: Neon-Glow-Effekte in `MainWindow`, `TransportBarControl`, `TransportDockWindow` sowie den globalen `Button`-/`ToggleButton`-Templates in `App.xaml` vollständig vom Text-Inhalt entkoppelt; `Viewbox`-Skalierung entfernt; dynamischer `TextFormattingMode` (`Display` bei 100 %, `Ideal` bei gebrochenen Skalierungen).
- **Konfigurierbares, kompaktes Touch-Dock**: `PAUSE ENDE` und `SET ENDE` besitzen dieselbe Hero-Größe wie `PLAY` / `ÜBERBLENDEN` / `FADE OUT` / `MODERATION` (`44 px` angedockt, einheitliches `UniformGrid` abgedockt). Neues `⚙ Felder`-Popup mit Einzel-Auswahl für Info-Leiste, Buttons, Zusatzleisten, Spaltenanzahl (`Auto`, `1`, `2`, `3`, `4`, `6`) und 1-Klick-Presets (*Live Touch*, *4 Kacheln*, *Alle Felder*).
- **Stabiles Ab-/Andocken**: Visual-Parent-Fehler (`ContentPresenter`) und ausgeblendeter „⧉ Abdocken“-Button nach Wieder-Andocken behoben (abgesichert durch STA-WPF-Unit-Test).

## v1.0.0
- Nativer Windows-Mediaplayer (.NET 8 WPF + NAudio WASAPI + SoundTouch DSP + TagLibSharp).
- Interaktive Wellenform mit Zoom, Cue-Punkten, Dual-Deck Crossfade, Fade-Out, 5-Band-EQ, Moderation-Ducking, 3 Browser-Fenstern, Tablet Web-Remote und Touch Portal Plugin.
