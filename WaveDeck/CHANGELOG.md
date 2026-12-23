# Changelog — WaveDeck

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
