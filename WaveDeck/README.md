# WaveDeck — Pro Audio Mediaplayer für Windows

Ein nativer Windows-Mediaplayer (.NET 8 WPF + NAudio WASAPI + SoundTouch DSP + TagLibSharp) für digitale Musikformate.

## Funktionen

- **Audioformate**: MP3, WAV, FLAC, OGG, M4A, AAC (sowie WMA, AIFF)
- **Interaktive Wellenform mit Zoom & Start-/Cue-Punkt**:
  - **Linksklick / Ziehen**: Direktes Springen (Seeking)
  - **Rechtsklick** oder **Shift + Linksklick** (oder Taste `C`): Start-/Cue-Punkt für den Track setzen
  - **Mausrad**: Stufenlos in die Wellenform hinein-/herauszoomen (`1x` – `32x`)
  - **Übersichtsleiste unten**: Bei aktivem Zoom verschiebbarer Ausschnitt
- **Skalierbare & Ab-/Andockbare Transportleiste**:
  - Start / Pause / Stop / Prev / Next / Repeat / Shuffle / Fade-Out / Crossfade direkt in der Größe skalierbar (`−` / `100%` / `+` oder Ziehen des Splitters darunter)
  - **⧉ Abdocken**: Öffnet die Transportleiste als eigenes, frei skalierbares Fenster (mit *„Mit Fenster skalieren“* und *„Immer im Vordergrund“*). Schließen oder **⤓ Andocken** setzt sie nahtlos zurück ins Hauptfenster.
- **3 Browser-Fenster (2 Dateifenster + Playlist-Browser)**:
  - **Wählbare & sortierbare Spalten** (`⚙ Spalten`): *Format*, *Größe*, *Hinzugefügt am*, *Geändert am*, *Dauer*, *Interpret* (bzw. *Tracks* im Playlist-Browser); Klick auf Spaltenkopf sortiert auf-/absteigend
  - **Frei belegbare Schnellauswahl-Buttons** (3 Slots pro Fenster): Rechtsklick zum Zuweisen des aktuellen Ordners oder freien Wählen von Ordner & Bezeichnung — oder einfach einen Ordner per Drag & Drop auf den Button ziehen!
  - **Zusätzliches Playlist-Browserfenster**: Zeigt `.m3u`, `.m3u8` und `.pls`-Playlists inkl. Track-Anzahl, Doppelklick zum Laden, Drag & Drop in die Playlist und *„💾 Hier speichern“*
  - Alle 3 Fenster sind einzeln über die Statusleiste ein-/ausblendbar
- **Pro-Audio Ausgang & Studio-Mixer mit Aktivierungs-Kontrollfeldern**:
  - **Soundkarte** (WASAPI) & **Ausgangskanäle** (z. B. `Kanal 1 + 2`, `Kanal 3 + 4`, Mono-Routing, L/R vertauscht)
  - **Fade-Out** (`0,5 s` – `20,0 s`) & **Crossfade** (`0,5 s` – `15,0 s`, automatisch oder manuell per `X`)
  - **Kontrollfelder (Checkboxen)** zum gezielten Aktivieren/Deaktivieren von **Gain**, **Pan**, **Tempo/Geschwindigkeit**, **Pitch-Lock** und **5-Band-Equalizer**

## Starten

Direkt starten über:
`bin\Release\net8.0-windows\WaveDeck.exe` (oder `Start_WaveDeck.cmd`)
