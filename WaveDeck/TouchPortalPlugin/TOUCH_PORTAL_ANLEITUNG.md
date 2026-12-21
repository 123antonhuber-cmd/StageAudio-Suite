# WaveDeck Plugin für Touch Portal Pro — Kurzanleitung

## 1. Plugin in Touch Portal importieren (3 Klicks)
1. Öffne **Touch Portal** auf dem PC.
2. Klicke oben rechts auf das **Zahnrad (Einstellungen)** → **Plugins** → **Plugin importieren (Import plug-in)**.
3. Wähle die fertige Datei:
   `C:\Users\123an\.gemini\antigravity\scratch\WaveDeck\TouchPortalPlugin\WaveDeckPlugin.tpp`
4. Bestätige die Sicherheitsabfrage (*„Vertrauen / Trust Always“*) — fertig! Touch Portal startet das Plugin ab sofort automatisch mit.

## 1b. Icon Pack importieren (46 Studio-Icons für Instanz 1 & 2)
1. Klicke in Touch Portal oben auf **Zahnrad (Einstellungen)** → **Icon-Paket importieren (Import Icon Pack)**.
2. Wähle die fertige Datei:
   `C:\Users\123an\.gemini\antigravity\scratch\WaveDeck\TouchPortalPlugin\WaveDeckIcons.tpi`
3. Alle 46 Icons (`256×256 px`, inklusive Cyan für Deck 1, Grün für Deck 2 sowie leuchtender Aktiv-/Warn-Zustände) stehen dir sofort in der Icon-Auswahl unter **WaveDeck Pro Audio Icons** zur Verfügung. Eine Gesamtübersicht findest du in `Icons_Uebersicht.png`.

> **Wichtig:** Starte **WaveDeck** (einmal für Instanz 1, ein zweites Mal für Instanz 2). Die Verbindung erfolgt automatisch lokal über Port `18401` (Instanz 1) und `18402` (Instanz 2) — auch wenn die WaveDeck-Fenster im Hintergrund liegen!

---

## 2. Beispiel-Buttons für dein Tablet-Deck

### ▶ Play / Pause (mit Live-Farbwechsel)
- **Bei Druck (On Pressed):** `WaveDeck: Play / Pause auf [Instanz 1]`
- **Bei Ereignis (On Event):**
  - *Wenn Instanz 1 Wiedergabe `Spielt` ist* → Button-Hintergrund **Grün/Cyan**, Text `⏸ PAUSE`
  - *Wenn Instanz 1 Wiedergabe `Pausiert` ist* → Button-Hintergrund **Dunkelgrau**, Text `▶ PLAY`

### ⏱ Restlaufzeit & Aktueller Titel (mit Gelb/Rot-Warnung!)
- **Button-Text:** `${value:wd_i1_remaining_time}` (oder kombiniert mit `${value:wd_i1_current_track}`)
- **Bei Ereignis (On Event):**
  - *Wenn Instanz 1 Restzeit-Warnung `Normal` ist* → Hintergrund **Dunkelblau**
  - *Wenn Instanz 1 Restzeit-Warnung `Warnung (<20s)` ist* → Hintergrund **Gelb/Orange**
  - *Wenn Instanz 1 Restzeit-Warnung `Kritisch (<10s)` ist* → Hintergrund **Rot**

### ⏭ Nächster Titel & Playlist-Restdauer (Info-Kachel)
- **Button-Text:** `Nächster: ${value:wd_i1_next_track}` + `Rest: ${value:wd_i1_playlist_remaining}`

### ↦ Überblenden (Crossfade) & ↘ Fade Out
- **Bei Druck:** `WaveDeck: Überblenden auf [Instanz 1] (Dauer: Aktuell / 2s / 4s / ...)`
- **Bei Druck:** `WaveDeck: Fade Out auf [Instanz 1] (Dauer: Aktuell / 3s / 5s / ...)`

### 🎙 Moderation (Normal ↔ Reduziert)
- **Bei Druck:** `WaveDeck: Moderation auf [Instanz 1]: Umschalten` *(oder `Beide Instanzen`!)*
- **Bei Ereignis:**
  - *Wenn Instanz 1 Moderation `Aktiv` ist* → Button leuchtet **Orange/Rot** (`🎙 MODERATION AKTIV`)
  - *Wenn Instanz 1 Moderation `Normal` ist* → Button **Neutral** (`🎙 Moderation`)

### 🎚 Lautstärke & Gain als Schieberegler (Slider)
- Lege in Touch Portal einen **Slider** an und wähle unter **Connectors**:
  - `WaveDeck: Lautstärke-Slider für [Instanz 1]` (oder `Instanz 2`)
  - `WaveDeck: Gain-Slider für [Instanz 1]` (oder `Instanz 2`)
- Die Slider arbeiten **bi-direktional** (Änderungen in WaveDeck bewegen den Slider am Tablet automatisch mit!).
