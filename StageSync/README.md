# StageSync – Live-System Sync, Versionierung & 3-2-1-Backup

**StageSync** ist eine eigenständige Windows-Anwendung für dein Live-Bühnensystem, um **Stageplayer**, **StagePlayer Pro** (`stageplayer_library.json` + Show-Backups) und **StageLight** (`config\scenes.json`, `patch.json`, `app_config.json`) sauber und nachvollziehbar nach dem **3-2-1-Prinzip** synchron zu halten.

---

## Die 3 Ziele im Überblick

### 1. Backup-PC (LAN / Windows-Freigabe)
- Synchronisiert einen **1:1-Live-Spiegel** (z. B. nach `\\BACKUP-PC\Live System\Stageplayer` und `\\BACKUP-PC\StageLight\config`).
- **Schutz der lokalen Geräte-Konfiguration:** Die lokale `%APPDATA%\StagePlayerPro\config.json` (Master/Backup-Rolle, ASIO-/MIDI-Treiber) wird auf dem Backup-PC **niemals überschrieben**.
- **Versionierung:** Jede Datei, die überschrieben oder gelöscht wird, landet zuvor unter `_StageSync_History\<Datum_Uhrzeit_Notiz>\`.

### 2. Externe USB-SSD (NTFS Hardlink-Snapshots)
- **Automatische Laufwerkserkennung:** Beim Einrichten legt StageSync eine eindeutige Kennungsdatei (`.stagesync_target.json`) an. Danach erkennt StageSync die SSD automatisch – egal welchen Laufwerksbuchstaben (`D:`, `E:`, `F:` …) Windows vergibt.
- **Voll-Snapshots ohne Speicher-Explosion:** Jeder Sicherungslauf erzeugt unter `Snapshots\<Datum_Uhrzeit_Notiz>\` einen vollständigen, im normalen Windows-Explorer nutzbaren Ordnerbaum. Unveränderte Dateien werden per **NTFS-Hardlink** verknüpft und belegen **0 Byte zusätzlichen Speicher**.
- **Offline Backup-PC Update per USB (`v1.1.0`):** Über **`Vom USB auf diesen PC syncen...`** (Karte 2) bzw. **`Ganzen Snapshot auf PC syncen...`** (Tab 2) lässt sich ein Backup-PC auch ohne Netzwerkfreigabe direkt vom angesteckten USB-Stick / der USB-SSD aktualisieren – inkl. Diff-Vorschau, vorherigem Sicherheitsbackup in `RestoreSafetyBackup` und Schutz der lokalen `StagePlayerPro App-Config`.

### 3. Cloud-Ordner (`Current\` + `History\`)
- Für lokale Cloud-Ordner (OneDrive, Google Drive, Dropbox, Nextcloud).
- Hält den aktuellen Stand in `Current\` und sichert geänderte/gelöschte Vorversionen kompakt in `History\<Datum_Uhrzeit_Notiz>\` (ohne Hardlinks, sodass nur echte Änderungen hochgeladen werden).
- **Bühnen-Check:** Zeigt direkt in der Karte an, ob ein Cloud-Client (`OneDrive.exe`, `GoogleDriveFS.exe`, `Dropbox.exe`, `nextcloud.exe`) im Hintergrund läuft.

---

## Ersteinrichtung Schritt für Schritt

1. **Backup-PC freigeben:**
   - Am Backup-PC den Ordner `C:\Daten\Live System\Stageplayer` (und optional `StageLight\config`) im Windows-Netzwerk mit Schreibrechten freigeben (z. B. `\\BACKUP-PC\Live System\Stageplayer`).
   - In StageSync bei **1. Backup-PC** über `Wählen...` auswählen.
2. **Externe USB-SSD (NTFS) initialisieren:**
   - USB-SSD anstecken und bei **2. Externe USB-SSD** über `Wählen / Init...` z. B. `E:\StageSync_Backup` wählen/anlegen.
   - StageSync speichert automatisch die eindeutige SSD-GUID.
3. **Cloud-Ordner wählen:**
   - Bei **3. Cloud-Ordner** z. B. `C:\Users\<Name>\OneDrive\StageSync_Backup` wählen.
   - Tipp für die Bühne: Den Cloud-Client nur zu Hause/im Proberaum laufen lassen, nicht im Autostart auf der Bühne.
4. **Datenpakete anpassen (optional):**
   - Über **Quellen & Ordner...** lassen sich Pfade prüfen oder weitere Ordner aus `C:\Daten\Live System` (z. B. `Mixing Station`, `DMX Control`, `Reaper`) hinzufügen.
   - Über die Häkchen auf jeder der 3 Karten steuerst du pro Ziel exakt, welche Pakete synchronisiert werden sollen.

---

## Sicherheit & Wiederherstellung

- **Vorschau vor jeder Änderung:** Jeder Sync zeigt zuerst eine komplette Diff-Liste (`NEU`, `GEÄNDERT`, `GELÖSCHT`) mit optionaler Versions-Notiz.
- **SHA-256 Tiefenprüfung:** Prüft per Knopfdruck Bit-genau, ob alle Dateien am Ziel lesbar und unverfälscht sind.
- **1-Klick-Wiederherstellung:** Im Tab **2. Versionen & Wiederherstellung** kannst du einzelne Dateien (z. B. eine `lights.json` oder `scenes.json`) oder ganze Song-Ordner zurückholen. Vor dem Überschreiben auf dem Haupt-PC erstellt StageSync automatisch eine Sicherheitskopie unter `%APPDATA%\StageSync\RestoreSafetyBackup\`.
