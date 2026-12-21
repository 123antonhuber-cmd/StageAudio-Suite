# WaveDeck — Schnellstart

WaveDeck ist der Pausen- und Zuspiel-Mediaplayer der **StageAudio Suite** (Windows x64) mit direkter **StageLight-Bridge**.

## 1. Starten
- Nach der Installation über das Startmenü (`StageAudio → WaveDeck`) oder portable über `WaveDeck.exe`.
- Wähle oben im Header bei Bedarf deine Soundkarte (WASAPI) und den Ausgangskanal (z. B. `Kanal 1 + 2`).

## 2. Verbindung zu StageLight herstellen
1. Starte **StageLight** (Standard-Adresse `http://127.0.0.1:8090`).
2. Klicke in der Transportleiste auf den Button **`StageLight 4.0s ▾`** (rechts neben `SET ENDE`).
3. Prüfe `Host / IP` und `Port` (Standard: `127.0.0.1:8090`) und klicke auf **`↻ Szenen laden`**.
4. Die Status-LED wechselt auf **Grün**, sobald StageLight erreichbar ist.
5. Wähle bei Bedarf die Ziel-Szenen aus den Dropdowns:
   - **Szene bei „Pause Ende“ (Set-Start-Licht):** Standard `21 Song Setstart` (`dmxc3_21_song_setstart`)
   - **Szene bei „Set Ende“ (Pausenlicht):** Standard `20 Song Setpause` (`dmxc3_20_song_setpause`)
6. Stelle die gemeinsame **Übergangszeit** für Audio & Licht ein (`0,5 s` – `20,0 s`, Standard `4,0 s`).

## 3. Live-Einsatz: „Pause Ende“ & „Set Ende“
- **`☀ PAUSE ENDE`**: Blendet den laufenden Pausen-Song sanft aus (**Audio Fade-Out**) und fährt gleichzeitig in StageLight das **Set-Start-Licht** mit derselben Fade-Zeit hoch.
- **`🎵 SET ENDE`**: Fährt in StageLight das **Pausenlicht** hoch und startet gleichzeitig die Pausenmusik sanft (**Audio Fade-In**) — pausierter/ausblendender Track wird eingeblendet, sonst startet der nächste (oder erste) Track der Playlist.
- Ist StageLight einmal nicht erreichbar, läuft der **Audio-Fade** in WaveDeck trotzdem zuverlässig durch und die Statusleiste zeigt einen kurzen Hinweis.

## 4. Weitere Funktionen
- **Wellenform & Cue-Punkte**: Linksklick = Springen, Rechtsklick / `Shift+Klick` / `C` = Cue setzen, Mausrad = Zoom.
- **Abdockbare Transportleiste**: `⧉ Abdocken` öffnet die gesamte Transportleiste inkl. `PAUSE ENDE` und `SET ENDE` als frei skalierbares Live-Bedienfeld.
- **Tablet Web-Remote**: Port `18401` (Instanz 1) / `18402` (Instanz 2) per QR-Code direkt in WaveDeck.
