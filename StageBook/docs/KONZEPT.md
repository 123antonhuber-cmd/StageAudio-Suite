# StageBook — Architektur- & Fachkonzept

**Modul:** `StageBook` (neues geplantes Modul der **StageAudio Suite**)  
**Status:** Konzeptphase (noch kein Anwendungscode)  
**Stand:** Dezember 2026  

---

## 1. Titel & Projektziel (Executive Summary)

**StageBook** ist das geplante Setlist-, Songsheet- und MIDI-Steuerungsmodul innerhalb der **StageAudio Suite** (neben `StagePlayer Pro`, `StageRec`, `StageLight`, `StageSync` und `WaveDeck`).

Ziel ist ein **vollwertiger, offline-fähiger BandHelper-Ersatz für 5 Bandmitglieder**, der zusätzlich die bestehende Bühnenarchitektur der Suite nativ erweitert:

- Zentrale Verwaltung von **Songs**, **Setlists**, **PDF-Sheets**, **persönlichen Songtexten**, **Notizen** und **persönlichen MIDI-Befehlssequenzen**.
- **Direkte 2-Wege-Integration in `StagePlayer Pro`** ohne Umbau am bestehenden Player (Senden per UDP-OSC `:9000`, Rückmeldung & 25-Hz-Playhead-Telemetrie per WebSocket `:8080`).
- **100 % internetfreier Bühnenbetrieb** mit umschaltbarem **Master/Slave-Broadcast** im lokalen Bühnen-WLAN.
- **Barriereoptimierter Reflow-Text-Modus** für den Drummer (nahtloser Zoom mit automatischem Zeilenumbruch und Hochkontrast-Farbschemata).

### Evaluierungsstrategie ohne Vorabkosten (0 € bis zur Entscheidung)

Die komplette Entwicklung, Konzeptprüfung und der Praxistest gegen `StagePlayer Pro` erfolgen **ohne Buchung eines Apple- oder Google-Developer-Accounts**:

| Plattform | Kosten & Laufzeit | Zweck in der Evaluierungsphase |
| :--- | :--- | :--- |
| **Windows PC & macOS** | 0 €, unbegrenzt | Vollständige App inkl. UI, Import, Cloud-Sync, WLAN-Broadcast und echter `StagePlayer Pro`-Kopplung |
| **Android (Tablet/Smartphone)** | 0 €, unbegrenzt (`.apk` / USB) | Echte Touch-Bedienung, **USB-MIDI & Bluetooth/CME WIDI**, WLAN-Broadcast |
| **iPad-Simulator (Xcode auf Mac)** | 0 €, unbegrenzt | Exaktes iPad-Layout, PDF-Ansicht, Drummer-Zoom, Netzwerk & `StagePlayer Pro` |
| **Echtes iPad (Probe-Test via Xcode)** | 0 € (kostenlose Apple-ID, 7 Tage Laufzeit pro Übertragung) | Test auf 1–3 echten iPads inkl. **CoreMIDI (USB & CME WIDI)** in realen Proben |
| **Supabase Free-Tier (EU Frankfurt)** | 0 € | Multi-User-Sync für 5 Test-Konten und ca. 135 MB Dokumente |

Erst **nach** erfolgreicher Erprobung im Proberaum entscheidet die Band, ob `StageBook` BandHelper dauerhaft ersetzt — und erst dann wird optional das **Apple Developer Program (99 $/Jahr)** für die ablauffreie Verteilung auf allen 5 iPads (z. B. via TestFlight oder *Unlisted App*) gebucht.

---

## 2. Anforderungsprofil (Festgelegte Eckdaten)

| Bereich | Festlegung |
| :--- | :--- |
| **Benutzer & Rollen** | **5 User** (`Bianca`, `Fuegi`, `Kessy`, `toni`, `Wolfi`), alle mit **Admin-Rechten** für gemeinsame Daten (Songs, Setlists); persönliche Daten strikt pro User getrennt |
| **Dokumentenvolumen** | Ca. **135 MB** gesamt (**471 PDFs, 90 JPG/JPEG-Bilder, 2 TXT-Dateien** im Backup vom 24.12.2026) — Viewer unterstützt **PDF, JPG/JPEG/PNG und TXT** |
| **Anzeige-Bedarf** | **4 User:** PDF-/Bild-Sheets + Notizen · **1 User (`Fuegi`, Drummer, sehbeeinträchtigt):** persönlicher Reflow-Songtext mit nahtlosem Zoom, automatischem Zeilenumbruch und Hochkontrast |
| **Komfortfunktionen** | Autoscroll (StagePlayer-synchron & Timer), Seitenwechsel (Touch/Wischen/Pedal/MIDI), persönliche Notizen |
| **Plattformen** | Primär **5× iPad (iPadOS)** · **Android als Backup** · Pflege je nach User auf **iPad, macOS oder Windows PC** |
| **Bühnenbetrieb** | **100 % Offline-Betrieb** im lokalen Bühnen-WLAN (alle 5 Geräte + `StagePlayer Pro` im selben Subnetz) |
| **Synchronisation (Live)** | **1 Master → 4 Slaves** Geräte-Broadcast im WLAN; **Master-Rolle jederzeit live umschaltbar** |
| **Hardware-MIDI** | **USB-MIDI (Kabel)** und **Bluetooth-MIDI (CME WIDI)** an persönliche Geräte (**`Wolfi`:** Nord electro 6D, RD800, Motif Rack · **`Fuegi`:** TD 12, SPD 20 · **`toni`:** FM9 via `FM9_Widi Bluetooth`) inkl. Preset- (Bank/PC) und Scene-Sequenzen (CC) |
| **Migration** | **BandHelper-Import** über **Projekt-JSON (`*.json`, z. B. `Sound Celebration 1.json`)**: 256 Songs, 28 Setlists (inkl. `set_list_set_name` / `set_list_pause_name`), 566 Dokument-Einträge, 9 MIDI-Geräte, 620 MIDI-/OSC-Presets (davon **136 `/stageplayer/song`-OSC-Presets**); optional `songs_*.txt` (TSV) für persönliche Texte |
| **Online-Sync & Sicherheit** | Sichere Cloud-Synchronisation (verschlüsselt, echte Benutzer-Logins, Schutz vor Datenverlust), kompatibel mit lokalem `StageSync`-Backup |

---

## 3. Technologie-Stack & Architektur-Überblick

### Technologie-Entscheidung

- **App-Framework:** **Flutter (Dart)** — eine gemeinsame Codebasis für `iPadOS`, `Android`, `Windows` und `macOS`.
- **Native MIDI-Plattformschicht (über Flutter Platform Channels):**
  - **`iPadOS` / `macOS`:** Swift + `CoreMIDI` + `CoreBluetooth` (USB-MIDI, BLE-MIDI / CME WIDI, RTP-MIDI).
  - **`Android`:** Kotlin + `android.media.midi` + Android BLE-MIDI.
  - **`Windows`:** WinMM / WinRT MIDI für Desktop-Tests, lokale Konfiguration und Proberaum-Einsatz.
- **Lokale Datenhaltung (Offline-First):**
  - Relationale Datenbank: **SQLite** (z. B. über `drift` mit typsicherem Schema und Migrationen).
  - Dokumenten-Cache: Lokales Dateisystem mit **SHA-256 Content-Addressing** (`assets/<sha256>.pdf`). Teilen sich mehrere Musiker dasselbe PDF, wird es lokal und in der Cloud **nur einmal** gespeichert (Deduplizierung).
- **Anzeige & Zeichnen:**
  - PDF-Rendering nativ/performant (z. B. `pdfrx` / PDFium bzw. Plattform-Renderer).
  - Vektor-Notizen als eigenes **JSON-Overlay** (normierte Koordinaten `0.0..1.0`) — plattformübergreifend identisch auf iPad, Android, Windows und macOS (im Gegensatz zum proprietären Apple `PencilKit`).

### Systemarchitektur

```mermaid
flowchart LR
    subgraph STAGE["Bühnen-WLAN (100 % offline, kein Internet nötig)"]
        M["StageBook Master (iPad / Android / PC)"]
        S1["StageBook Slave 1 (iPad)"]
        S2["StageBook Slave 2 (iPad)"]
        S3["StageBook Slave 3 (iPad / Drummer Reflow)"]
        S4["StageBook Slave 4 (iPad / Backup)"]
        SP["StagePlayer Pro (PC/Mac)"]
    end

    subgraph MIDI["Persönliche Bühnengeräte (lokal pro Musiker)"]
        FM9["Fractal FM-9 (USB / CME WIDI)"]
        KB["Keyboards (USB / CME WIDI)"]
        ED["E-Drum (USB / CME WIDI)"]
    end

    subgraph CLOUD["Online-Sync & Backup (nur außerhalb der Bühne)"]
        SB["Supabase EU Frankfurt (TLS + RLS + 1 GB Storage)"]
        SYNC["StageSync (3-2-1 ZIP-Backup)"]
    end

    M -- "LAN-Broadcast (UDP :45460 + WS/TCP)" --> S1
    M -- "LAN-Broadcast" --> S2
    M -- "LAN-Broadcast" --> S3
    M -- "LAN-Broadcast" --> S4

    M -- "OSC UDP :9000 (/stageplayer/...)" --> SP
    SP -- "HTTP /api/state & WS :8080 (25 Hz Telemetrie)" --> M
    SP -. "WS :8080 (Live-Status & Playhead)" .-> S1
    SP -. "WS :8080 (Live-Status & Playhead)" .-> S3

    M -- "CoreMIDI / Android MIDI" --> FM9
    S1 -- "CoreMIDI / Android MIDI" --> KB
    S3 -- "CoreMIDI / Android MIDI" --> ED

    M <-. "Delta-Sync bei Internet" .-> SB
    M -. "ZIP-Export" .-> SYNC
```

---

## 4. Datenmodell & Multi-User-Konfliktschutz (Alle 5 = Admin)

Grundprinzip: **Gemeinsame Banddaten** und **persönliche Musikerdaten** sind im Datenbankschema strikt getrennt. Dadurch sind gleichzeitige Offline-Änderungen an persönlichen Texten, PDF-Markierungen oder MIDI-Presets **strukturell konfliktfrei**.

### Gemeinsame Band-Entitäten (alle 5 User = Admin)

| Entität | Felder | Hinweise |
| :--- | :--- | :--- |
| **`BandUser`** | `id` (UUID), `displayName`, `role` (`admin`), `preferredViewMode` (`pdf` \| `reflowText`), `contrastTheme`, `defaultDeviceName`, `updatedAt` | Repräsentiert die 5 Bandmitglieder |
| **`Song`** | `id` (UUID), `title`, `artist`, `musicalKey`, `bpm`, `durationSec`, `stagePlayerSongName`, `stagePlayerSongId`, `sharedNotes`, `tags[]`, `updatedAt`, `updatedBy`, `deletedAt` | Verknüpfung zu `StagePlayer Pro` über `stagePlayerSongName` (Ordner-/Songname) und optional `stagePlayerSongId` |
| **`Setlist`** | `id` (UUID), `name`, `gigDate`, `venue`, `notes`, `updatedAt`, `updatedBy`, `deletedAt` | Kopfdaten einer Setlist |
| **`SetlistEntry`** | `id` (UUID), `setlistId`, `sortOrder`, `entryType` (`song` \| `setBreak` \| `note`), `songId` (nullable), `label`, `updatedAt`, `deletedAt` | Unterstützt Set-Trenner/Pausen und mehrfache Verwendung desselben Songs |
| **`DocumentAsset`** | `sha256` (PK), `originalFilename`, `mimeType`, `byteSize`, `pageCount`, `localPath`, `storagePath`, `uploadedAt`, `uploadedBy` | Content-addressed & dedupliziert; unveränderliche Dateien |

### Persönliche User-Entitäten (strikt pro `(userId, songId)` — 0 % Konfliktgefahr)

| Entität | Felder | Zweck |
| :--- | :--- | :--- |
| **`UserSongSettings`** | `userId`, `songId`, `viewMode` (`pdf` \| `reflowText`), `documentSha256`, `reflowLyricsText`, `fontSizePt`, `lineHeight`, `contrastPreset`, `autoscrollMode` (`off` \| `stagePlayerSync` \| `timer`), `autoscrollDelaySec`, `autoscrollDurationSec`, `scrollAnchorsJson`, `annotationsJson`, `personalNotes`, `midiPresetId`, `midiStepsJson`, `updatedAt` | Alle persönlichen Einstellungen, Texte, PDF-Zuordnungen, Notizen und MIDI-Sequenzen |
| **`MidiDeviceSlot`** *(rein lokal am Gerät)* | `slotId`, `displayLabel` (z. B. `Fractal FM-9`), `transportType` (`usb` \| `ble` \| `rtp` \| `desktop`), `systemPortId`, `defaultChannel`, `pcNumberingMode` (`0-127` \| `1-128`) | Wird **nicht** zwischen User-Geräten überschrieben, da jeder Musiker eigene Ports/Adapter nutzt |
| **`ConflictCopy`** | `id`, `entityType`, `entityId`, `originalTitle`, `payloadJson`, `createdAt`, `conflictWithUser`, `resolved` | Automatische Sicherungskopie bei konkurrierenden Offline-Änderungen an gemeinsamen Daten |

### Normiertes Vektor-Annotationsformat (`annotationsJson`)

Statt proprietärer Pixel- oder OS-Daten werden PDF-Anmerkungen pro Seite mit Koordinaten im Bereich `0.0..1.0` gespeichert:

```json
{
  "schemaVersion": 1,
  "pages": {
    "1": [
      {
        "id": "ann-001",
        "type": "stroke",
        "tool": "highlighter",
        "color": "#FFE066",
        "opacity": 0.4,
        "width": 0.018,
        "points": [[0.12, 0.34], [0.28, 0.34], [0.46, 0.35]]
      },
      {
        "id": "ann-002",
        "type": "text",
        "x": 0.65,
        "y": 0.12,
        "text": "2x länger ausklingen!",
        "color": "#FF4D4D",
        "fontScale": 0.024
      }
    ]
  }
}
```

### Konflikt- & Löschschutz (da alle 5 User Admin sind)

- **Persönliche Daten:** Durch den Verbundschlüssel `(userId, songId)` überschreiben sich zwei Musiker nie gegenseitig.
- **Gemeinsame Daten (`Song`, `Setlist`):** *Last-Write-Wins* auf Datensatz-/Feldebene anhand `updatedAt` (UTC). Verdrängt eine neuere Offline-Änderung eine andere noch nicht synchronisierte Bearbeitung, wird die unterlegene Fassung automatisch als **`ConflictCopy`** (z. B. *„Setlist Stadtfest (Konflikt-Kopie Jörg)“*) gesichert und im Sync-Status markiert — **nichts geht still verloren**.
- **Soft-Delete-Papierkorb:** Gelöschte Songs und Setlists erhalten zuerst nur einen Zeitstempel `deletedAt` und bleiben **30 Tage** lang mit einem Tipp wiederherstellbar.

---

## 5. Anzeige- & Bühnen-UI-Konzept

### Live-Ansicht (Bühnenmodus — Layout-Skizze)

```text
+---------------------------------------------------------------------------------+
| [MASTER]  |  SP: OK "Song X" [▶ 01:42 / -02:18]  |  MIDI: ● OK [↻]  | [Setlist] |
+--------------------+------------------------------------------------------------+
| AKTIVE SETLIST     |                                                            |
| [Suche...        ] |                                                            |
|                    |            HAUPTBEREICH                                    |
| --- SET 1 ---      |                                                            |
|  1. Intro          |   Modus A (4 User): PDF-Viewer + Vektor-Notiz-Overlay      |
| ▶2. Song X    124  |      • Tap links/rechts blättern, Wischen, Pedal / MIDI-In |
|  3. Song Y     98  |      • Toolbar: Stift | Marker | Radierer | Textnotiz      |
|  4. Medley    132  |                                                            |
|                    |   Modus B (Drummer): Reflow-Text (Barriereoptimiert)       |
| --- PAUSE ---      |      • Nahtloser Zoom (16–84 pt) mit autom. Zeilenumbruch  |
|  5. Song Z    110  |      • Hochkontrast: Gelb/Schwarz, Weiß/Schwarz, Grün/Schw.|
|                    |      • Abschnitts-Jump (Intro / Verse / Chorus / Solo)     |
|                    |                                                            |
+--------------------+------------------------------------------------------------+
| [< Zurück]  [Weiter >]  |  [AutoScroll: SP]  |  [A-][A+]  |  [Sc1][Sc2][Sc3][Sc4] |
+---------------------------------------------------------------------------------+
```

### Top-Bar (immer kompakt sichtbar, maximal 1 Zeile)

- **Master/Slave-Badge:** Zeigt klar, welches Gerät aktuell Master ist (z. B. `MASTER` grün / `SLAVE ← Anton` grau). Tipp auf *„Master übernehmen“* öffnet eine kurze Sicherheitsabfrage gegen versehentliches Tippen.
- **`StagePlayer Pro`-Status-Pill:**
  - Verbindungspunkt (verbunden / offline)
  - Bestätigung des geladenen Songs (**grün** bei Übereinstimmung mit StageBook-Song, **amber/rot** bei Abweichung)
  - Play/Stop-Status und Zeitangabe (`01:42 / -02:18`)
  - Optional dezente Warnung bei `clip` oder steigenden `xruns`
- **MIDI-Status-LED:** Zeigt USB/BLE-Verbindungsstatus + dedizierter **`[↻]`-Button („MIDI erneut senden“)**.
- **Quick-Setlist-Toggle:** Blendet die Setlist-Seitenleiste für maximale Fläche ein/aus.

### Modi im Hauptbereich

1. **PDF-Modus (4 User):**
   - Gestochen scharfes Rendering, Einzelseiten- oder Doppelseiten-Ansicht (Querformat).
   - Konfigurierbare Tap-Zonen (z. B. links 20 % zurück, rechts 20 % vor), Swipe-Geste, Bluetooth-Fußschalter (`PageUp`/`PageDown`/Pfeiltasten) und optional eingehender MIDI-CC.
   - Zuklappbare Zeichen-Toolbar: Stift, transparenter Marker, Radierer, Textnotiz, Rückgängig/Wiederherstellen.

2. **Drummer-Modus (Reflow-Text, barriereoptimiert):**
   - Stufenloser Zoom per Pinch-Geste sowie großen **`A- / A+`** Buttons (z. B. **16 pt bis 84 pt**) mit **echtem automatischem Zeilenumbruch (Reflow)** — niemals horizontales Scrollen.
   - Wählbare **Hochkontrast-Themes:** *Gelb auf Tiefschwarz*, *Weiß auf Tiefschwarz*, *Grün auf Schwarz*, *Schwarz auf Weiß* (für Open-Air bei Sonne).
   - Abschnitts-Quick-Jump-Chips (`Intro`, `Strophe`, `Refrain`, `Solo`, `Bridge`, `Outro`) bei erkannten Überschriften/Markern.
   - Großes, einblendbares persönliches Notiz-Banner (z. B. *„Count-in 4 Takte auf Hi-Hat“*).

### Autoscroll & Seitenwechsel

- **Modus 1 — `stagePlayerSync` (StagePlayer-Pro-synchron):**
  - Verwendet die Live-Playhead-Werte `pos` und `rem` aus dem WebSocket `:8080`.
  - Startet exakt bei Play, stoppt bei Stop und springt bei Seek auf die richtige Position.
  - Unterstützt optionale **Scroll-/Seiten-Anker** (`scrollAnchorsJson`: z. B. `01:15 → Seite 2` oder `01:40 → 62 % Textposition`).
- **Modus 2 — `timer` (für Songs ohne Backingtrack):**
  - Berechnet Geschwindigkeit aus `durationSec` und konfigurierbarer Start-Verzögerung (`autoscrollDelaySec`).
- **Touch-Override:** Berührt oder scrollt der Musiker manuell, pausiert Autoscroll kurz (bzw. bis zum Tipp auf *„Fortsetzen“*), damit die Ansicht niemals gegen die Hand arbeitet.

---

## 6. MIDI-Engine (USB-MIDI & Bluetooth / CME WIDI)

### Logische Geräte-Slots pro User

Jeder Musiker legt lokal an seinem Gerät logische Slots an — z. B. `Fractal FM-9`, `Keyboard 1`, `E-Drum` — und ordnet diesen Slots den aktuell physisch angeschlossenen **USB-MIDI-** oder **Bluetooth-/CME-WIDI-Port** zu. Dadurch bleiben die Song-MIDI-Presets portabel (z. B. zwischen Haupt-iPad und Android-Backup), ohne dass sich die Port-IDs gegenseitig überschreiben.

### Befehlssequenzen pro Song (`midiStepsJson`)

Ein Song kann beliebig viele geordnete Schritte an ein oder mehrere Zielgeräte senden:

| Schritttyp | Parameter | Praxisbeispiel |
| :--- | :--- | :--- |
| **`bankMsb`** | Gerät, Kanal (1–16), Wert (0–127) | `CC#0 = 2` (Bank-Umschaltung Preset-Bank) |
| **`bankLsb`** | Gerät, Kanal (1–16), Wert (0–127) | `CC#32 = 0` |
| **`programChange`** | Gerät, Kanal (1–16), Nummer (`0–127` oder Anzeige `1–128`) | Fractal FM-9 Preset-Wechsel |
| **`controlChange`** | Gerät, Kanal (1–16), CC#, Wert (0–127) | FM-9 Scene-Wahl (z. B. `CC#34 = 0..7`) |
| **`delayMs`** | Millisekunden (`10..500 ms`) | **30–80 ms Pause** nach Preset-Wechsel, bevor die Scene-CC gesendet wird (verhindert verschluckte Szenen am FM-9!) |

### Auslöseverhalten & Stabilität

- **Automatisch beim Songwechsel:** Sowohl bei lokalem Wechsel (Master) als auch beim Empfang von `SELECT_SONG` (Slaves) feuert jedes Gerät **ausschließlich seine eigenen** MIDI-Befehle lokal.
- **Optionale Live-MIDI-Buttons:** Konfigurierbare Schnell-Buttons am unteren Bildschirmrand (z. B. `Scene 1–4`, `Boost`, `Tuner`) für Eingriffe während des Songs.
- **BLE-MIDI / CME WIDI Schutz:** Automatischer Reconnect bei Verbindungsverlust, gut sichtbare Status-LED in der Top-Bar, und 1-Tipp-Button **`[↻] MIDI erneut senden`**.

---

## 7. Bühnen-Netzwerk & Integration mit `StagePlayer Pro`

### A) Gerät-zu-Gerät Broadcast im Bühnen-WLAN (ohne Internet, ohne PC-Zwang)

- **Discovery & Transport:**
  - UDP-Port **`45460`** für Auto-Discovery (`HELLO` / Heartbeat im lokalen Subnetz).
  - Zuverlässige Zustellung der Steuerbefehle per lokalem WebSocket/TCP-Kanal zum aktiven Master (oder zuverlässigem UDP mit Sequenznummer + ACK/Retransmit).
- **Master-Wahl & Umschaltung (Anti-Split-Brain):**
  - Jede Master-Übernahme erhöht eine monotone Epoche **`masterEpoch` (`uint64`)** und sendet `CLAIM_MASTER(epoch, deviceId, userName)` per Broadcast.
  - Alle Geräte akzeptieren automatisch den Master mit der **höchsten `masterEpoch`**. Ein alter Master tritt sofort zurück — zwei gleichzeitige Master sind ausgeschlossen.
  - Fällt das Master-iPad aus, kann jedes der anderen 4 Geräte in **< 1 Sekunde** die Master-Rolle übernehmen.
- **Ablauf eines Songwechsels:**
  1. Master wählt Song `X` in Setlist `Y`.
  2. Master sendet `SELECT_SONG(epoch, seq, setlistId, entryId, songId, stagePlayerSongName)` an alle Slaves.
  3. **Nur der aktive Master** sendet die OSC-Nachricht an `StagePlayer Pro` (keine Doppel-Trigger!).
  4. Jedes Gerät (Master + 4 Slaves) lädt sofort seine persönliche Ansicht (PDF oder Drummer-Reflow-Text) und sendet lokal seine persönlichen MIDI-Befehle.
- **Bonus — Offline-LAN-Sync:** Wurde im Proberaum ohne Internet kurzfristig eine Setlist angepasst, kann der Master per Knopfdruck die aktuelle Setlist direkt im Bühnen-WLAN an die Slaves verteilen.

### B) Exakte Kopplung mit `StagePlayer Pro` (ohne Umbau an `StagePlayer Pro`!)

#### 1. Ausgehend: Steuerung per UDP-OSC an Port `9000`

Referenz: [`StagePlayerPro/src/Network/OscRemoteServer.cpp`](../../StagePlayerPro/src/Network/OscRemoteServer.cpp)

| OSC-Adresse | Argument | Funktion in `StagePlayer Pro` |
| :--- | :--- | :--- |
| `/stageplayer/song` | String (Name/Ordner) oder Int/Float (ID) | Song-Auswahl (prüft zuerst Name/Ordner, dann Fallback auf ID) |
| `/stageplayer/song/name` | String | Explizite Song-Auswahl nach Name/Ordnername |
| `/stageplayer/song/id` | Int (1-basiert) | Explizite Song-Auswahl nach ID (Bibliothek oder Playlist je nach Setting) |
| `/stageplayer/startstop` | *(ohne / beliebig)* | Start/Stopp-Toggle (inkl. 5-s-Doppeltrigger-Schutz gegen versehentlichen Stopp) |
| `/stageplayer/havarie` | *(ohne / beliebig)* | Havarie-Mute-Toggle (mit 250-ms-Prellschutz) |

> **Wichtiger Hinweis für das `StagePlayer Pro`-Setup:**  
> Im OSC-Sender-IP-Filter sollte der Modus **`Eingetragene`** verwendet werden, mit den IPs aller 5 Band-Geräte in `allowedSenders`. Dadurch darf jedes Gerät nach einer Master-Übernahme sofort steuern. *(Hinweis: `OscRemoteServer.h` unterstützt beliebig viele `allowedSenders`; im bestehenden UI-Dialog von `StagePlayer Pro` sind aktuell 4 benannte Slots sichtbar — bei Bedarf kann später der 5. Slot im Dialog nachgezogen werden.)*

#### 2. Eingehend: Live-Rückmeldung per HTTP & WebSocket auf Port `8080`

Referenz: [`StagePlayerPro/src/Web/StageWebServer.cpp`](../../StagePlayerPro/src/Web/StageWebServer.cpp)

- **`GET http://<host>:8080/api/state`**  
  Liefert den vollständigen JSON-Zustand (`"type":"state"`) inkl. Songliste/Bibliothek — ideal für einen automatischen Abgleich der `stagePlayerSongName`-Verknüpfungen in StageBook.
- **`WS ws://<host>:8080/ws`**  
  Sendet sofort nach Verbindungsaufbau den Vollzustand (`"type":"state"`), anschließend ca. **25× pro Sekunde** Live-Telemetrie (`"type":"telemetry"`) sowie Hinweise (`"type":"notice"`):

| Feld in `telemetry` | Typ | Nutzung in StageBook |
| :--- | :--- | :--- |
| `pos` | double (s) | Aktuelle Playhead-Position → exaktes **StagePlayer-synchrones Autoscroll** |
| `rem` | double (s) | Restspielzeit → große Anzeige in der Top-Bar (`-02:18`) |
| `playing` | bool | Play/Stop-Status (grüne/graue Status-Pill, Autoscroll Start/Pause) |
| `stopArm` | double (s) | Countdown des 5-s-Doppeltrigger-Stoppschutzes |
| `cpu`, `xruns` | number | Dezente Warnanzeige bei Audio-Auslastung/Dropouts |
| `lim`, `clip` | bool | Dezente Pegel-/Clipping-Warnung |

---

## 8. Cloud-Sync, Sicherheit & Backup

### Offline-First-Prinzip

Jede Änderung (Song, Setlist, Notiz, Text, MIDI-Preset) wird **zuerst sofort lokal** in SQLite bzw. im Asset-Cache gespeichert und in eine persistente `sync_queue` eingereiht. Besteht Internetzugang, synchronisiert ein Hintergrund-Worker die Änderungen asynchron im Delta-Verfahren.

### Empfohlenes Cloud-Backend: Supabase (EU Frankfurt)

Gegenüber Google Drive vermeidet Supabase den 7-Tage-OAuth-Ablauf bei privaten Apps sowie Dateisystem-Konflikte bei gleichzeitiger Bearbeitung:

- **Sicherheit:** TLS-Verschlüsselung, 5 echte Benutzerkonten (E-Mail + Passwort), **Row-Level Security (RLS)** strikt auf den gemeinsamen Band-Workspace beschränkt.
- **Kapazität:** Ca. **135 MB** deduplizierte PDFs + **< 5 MB** strukturierte Datenbank → rund **13 %** des kostenlosen 1-GB-Storage-Limits und < 2 % des 500-MB-Datenbank-Limits.
- **Austauschbarkeit:** Der Sync-Client liegt hinter einem abstrakten **`SyncBackend`-Interface** (ermöglicht bei Bedarf späteren Wechsel zu Firebase, WebDAV/NAS oder Self-Hosting).
- **Transparenter Hinweis zum Free-Tier:** Supabase pausiert kostenlose Projekte nach **7 Tagen kompletter Inaktivität** (1-Klick-Reaktivierung im Dashboard). Als einfache Gegenmaßnahme dient ein wöchentlicher automatischer Keep-Alive-Ping (z. B. über GitHub Actions oder den Backup-PC). Auf der Bühne hat selbst eine Cloud-Pause dank Offline-First **null Auswirkung**.

### 3-2-1 Backup & `StageSync`-Kompatibilität

- **1-Klick-Band-Export (`.zip`):** Enthält einen vollständigen, menschenlesbaren JSON-Export aller Songs, Setlists, User-Einstellungen und Vektor-Notizen sowie den Ordner `assets/` mit allen deduplizierten PDFs.
- Dieser Export-Ordner lässt sich direkt in das bestehende **`StageSync`**-Backup-Konzept (USB-SSD, Backup-PC, NTFS-Hardlink-Snapshots) einbinden.

---

## 9. BandHelper-Migrationskonzept (Import-Assistent)

Der integrierte Import-Assistent übernimmt bestehende BandHelper-Exporte schrittweise mit Vorschau vor dem endgültigen Import:

| Exportquelle aus BandHelper | Format | Übernahme in StageBook |
| :--- | :--- | :--- |
| **Songs / Repertoire** | CSV / Tab-delimited TXT | Interaktives Spalten-Mapping: Titel, Interpret, Tonart, BPM, Dauer, Songtexte (inkl. persönlichem Drummer-Text), benutzerdefinierte Felder, MIDI-Hinweise |
| **Setlists** | CSV / TXT | Übernahme der Setlist-Namen, Termine, Reihenfolge und Set-Trenner inkl. Fuzzy-Matching gegen importierte Songs |
| **PDF-Dokumente** | Ordner / `.zip` | Automatische Zuordnung anhand Dateiname ↔ Songtitel (normalisiert); uneindeutige Treffer werden in einer Review-Liste manuell bestätigt |

> **Hinweis zu bestehenden BandHelper-Anmerkungen:**  
> BandHelper speichert eigene Freihand-Zeichnungen in einem nicht offengelegten Format. Für die Migration wird empfohlen, wichtige markierte PDFs aus BandHelper einmalig als **„PDF mit eingebrannten Anmerkungen“** zu exportieren. Alle neuen Notizen in StageBook werden anschließend plattformübergreifend editierbar als Vektor-JSON gespeichert.

---

## 10. Gestufter Umsetzungs- & Evaluierungsplan

| Etappe | Umfang | Testplattformen (0 €) | Abnahme- / Lernziel |
| :--- | :--- | :--- | :--- |
| **1. Prototyp & Live-Kern** | Flutter-Projektstruktur, SQLite (`drift`), Songs/Setlists, PDF-Viewer, Drummer-Reflow-Text (Zoom + Hochkontrast), umschaltbarer Master/Slave-WLAN-Broadcast, `StagePlayer Pro`-Kopplung (OSC `:9000` + WS `:8080`) | Windows, macOS, Android, iPad-Simulator | Erster echter Live-Test direkt gegen `StagePlayer Pro` |
| **2. MIDI-Engine** | Native Bridges (`CoreMIDI`, Android MIDI, Desktop-MIDI), lokale Geräte-Slots, Befehlssequenzen mit `delayMs` (Fractal FM-9, Keyboards, E-Drum), Live-MIDI-Buttons | Android, macOS, Windows + kostenloser 7-Tage-Test auf 1–2 iPads | Zuverlässiges Preset- & Scene-Switching per USB & CME WIDI im Proberaum |
| **3. Cloud-Sync & Migration** | `SyncBackend`-Interface, Supabase EU (TLS, RLS, Delta-Sync, SHA-256-Deduplizierung, Konfliktkopien, Soft-Delete), BandHelper-Import-Assistent, ZIP-Backup | Alle Testgeräte | Vollständige Generalprobe mit den realen ~135 MB Band-Daten |
| **4. Bühnen-Feinschliff & Entscheidung** | PDF-Vektor-Notizen (Stift/Marker/Text), `stagePlayerSync`- & Timer-Autoscroll inkl. Scroll-Anker, Fußschalter-/MIDI-Blättern, Feinschliff UI | Alle verfügbaren Geräte inkl. Probe-iPads | **Go/No-Go-Entscheidung gegen BandHelper** (bei Go: optional Apple Developer Account für dauerhafte Verteilung auf alle 5 iPads) |

---

## 11. Offene Punkte vor Start von Etappe 1

- [ ] **Beispiel-Export aus BandHelper** sichten (CSV/TXT-Spaltenstruktur), um das Import-Mapping exakt zuzuschneiden.
- [ ] **Entwicklungsumgebung prüfen:** Verfügbarkeit von Flutter SDK, Android SDK und Xcode auf dem Mac.
- [ ] **5. Sender-IP-Slot in `StagePlayer Pro`:** Prüfen, ob im `OscRemoteDialog` von `StagePlayer Pro` ein 5. Slot ergänzt werden soll, damit alle 5 Band-Geräte namentlich im Sender-Filter geführt werden können.
- [ ] **Kriterium für Go/No-Go festlegen:** Welche 3–5 Praxistests muss `StageBook` im Proberaum gegenüber BandHelper bestehen, damit die Band den Wechsel beschließt?
