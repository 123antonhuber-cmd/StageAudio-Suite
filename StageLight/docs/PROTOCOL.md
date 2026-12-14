# StageLight ↔ StagePlayer — Protokoll- & Datenverträge (Phase 5 Live-Protokoll)

Dieses Dokument definiert die Schnittstellen zwischen **StageLight** (Standard-Port `8090`), dem Web-UI (`ws://<host>:8090/ws/ui`) und **StagePlayer** (`ws://127.0.0.1:8090/ws/stageplayer`).

---

## 1. Ports & Endpunkte

| Dienst | Port | Pfad / Zweck |
| :--- | :--- | :--- |
| **StagePlayer Web-Remote** | `8080` | Bestehender HTTP/WS-Server von StagePlayer |
| **StageLight Web-UI** | `8090` | HTTP `GET /` sowie WebSocket `ws://<host>:8090/ws/ui` |
| **StageLight ↔ StagePlayer Bridge** | `8090` | Lokaler WebSocket `ws://127.0.0.1:8090/ws/stageplayer` |

---

## 2. Nachrichten: StageLight → StagePlayer

### `hello` (Verbindungsaufbau)
```json
{
  "type": "hello",
  "app": "StageLight",
  "version": "0.1.0",
  "capabilities": ["scenes", "beatSync", "transportAutomation", "liveTriggers"]
}
```

### `scene_library` (bei Connect und bei `scenes.json`-Hot-Reload)
```json
{
  "type": "scene_library",
  "version": 1,
  "scenes": [
    { "id": "auto_start_warm", "name": "Auto-Start Grundlicht", "category": "base" },
    { "id": "pause_warm", "name": "Pause / Ansage Warm", "category": "pause" },
    { "id": "stage_blue_wave", "name": "Blue Stage Wave", "category": "song" }
  ]
}
```

---

## 3. Nachrichten: StagePlayer → StageLight

### `transport_state` (Play / Stop / Seek)
```json
{
  "type": "transport_state",
  "state": "playing",
  "songId": "song_042",
  "positionMs": 42150,
  "bpm": 124.0
}
```
Bei `"state": "stopped"` wechselt StageLight (sofern aktiv) automatisch weich in das konfigurierte Pausenlicht (`pause_warm`).

### `beat_sync` (Beat-Impuls inkl. Latenz-Vorlauf)
```json
{
  "type": "beat_sync",
  "bpm": 124.0,
  "beatInBar": 1,
  "barIndex": 12,
  "leadMs": 15
}
```
`beatInBar == 1` führt einen sauberen Phase-Reset der mathematischen Wellenfunktionen auf Taktanfang aus.

### `trigger_scene` (Cue aus `lights.json` oder Seek-Rekonstruktion)
```json
{
  "type": "trigger_scene",
  "sceneId": "stage_blue_wave",
  "fadeMs": 400
}
```

---

## 4. Nachrichten: Web-UI (`/ws/ui`)

### StageLight → Browser (`state_snapshot`)
Enthält Live-Zustand für die virtuelle Lichtleiste (`8× RGB + 2× CW/WW`), Status-Ampel (`fx5Connected`, `syncConnected`, `bpm`, `beatInBar`), aktive `sceneId`, Master-Dimmer (Ebene A / Ebene B) und aktive Live-Trigger.

### Browser → StageLight (`live_trigger` / Steuerung)
- `set_master` (`layer: "front" | "backlight"`, `value: 0.0..1.0`)
- `trigger_scene` (`sceneId`, optional `fadeMs`)
- `live_trigger` (`action: "announce" | "blinder_down" | "blinder_up" | "soft_blackout" | "hard_blackout"`)
- `tap_tempo` (Zeitstempel / Puls)

---

## 5. Song- & Konfigurationsdateien

- `config/app_config.json`: Lokale Einstellungen (Port, FPS, Gamma, FX5-Parameter, Auto-Start-Look).
- `config/patch.json`: Hardware-Zuordnung der 8× Backlight-PARs und 2× Front-Scheinwerfer inkl. Kanalmodi, Startadressen und Farbkalibrierung.
- `config/scenes.json`: Szenen-Baukasten mit unveränderlichen `id`-Werten und Hot-Reload.
- `<Song-Ordner>/beats.json` (ab Phase 6): Zeitstempel aller Beats & Beat-1-Marker aus der Clickspur-Analyse.
- `<Song-Ordner>/lights.json` (ab Phase 7): Zeitgestempelte Licht-Cues pro Song über feste `sceneId`-Referenzen.
