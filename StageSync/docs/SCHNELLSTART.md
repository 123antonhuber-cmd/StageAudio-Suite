# Schnellstart-Anleitung — StageSync (v1.1.0)

**StageSync** hält dein komplettes **StageAudio**-Bühnensystem (Songs, `stageplayer_library.json`, `beats.json`, `lights.json`, `wing.json` und StageLight-Configs) nach dem **3-2-1-Prinzip** synchron.

---

## 1. Installation
- **Windows-Installer:** `StageSync_Setup_v1.1.0.exe` ausführen.
- **Portable-Version:** ZIP-Archiv entpacken und `StageSync.exe` starten.

---

## 2. Die 3 Sync-Ziele einrichten
1. **Backup-PC (LAN / Windows-Freigabe):**
   - Auf dem Backup-Laptop den gewünschten Zielordner im Netzwerk freigeben und in StageSync unter **1. Backup-PC → Wählen...** verknüpfen.
   - Lokale Geräte-Konfigurationen (`%APPDATA%\StagePlayerPro\config.json` etc.) bleiben auf dem Backup-PC unangetastet.
2. **Externe USB-SSD (NTFS-Snapshots):**
   - USB-SSD anschließen und über **2. Externe USB-SSD → Wählen / Init...** initialisieren.
   - StageSync legt `.stagesync_target.json` an und erkennt die SSD künftig auch bei wechselnden Laufwerksbuchstaben automatisch.
   - Jeder Snapshot legt eine vollständige Ordnerstruktur an, nutzt für unveränderte Dateien aber **NTFS-Hardlinks** (0 Byte Mehrverbrauch).
3. **Cloud-Ordner (`Current\` + `History\`):**
   - Lokalen Sync-Ordner (OneDrive, Google Drive, Dropbox, Nextcloud) wählen.
   - Tipp: Den Cloud-Client im Proberaum/zu Hause aktivieren, auf der Bühne pausieren (StageSync warnt in der Karte, falls ein Cloud-Client aktiv ist).

---

## 3. Sicherer Arbeitsablauf
1. **Quellen & Ordner...** prüfen und pro Zielkarte die gewünschten Datenpakete anhaken.
2. **Sync starten** — StageSync zeigt immer zuerst eine vollständige **Diff-Vorschau** (`NEU`, `GEÄNDERT`, `GELÖSCHT`). Erst nach deiner Bestätigung (optional mit Versions-Notiz) wird geschrieben.
3. **SHA-256-Tiefenprüfung:** Verifiziert Bit-genau die Integrität der gesicherten Dateien.
4. **Wiederherstellung (Tab „2. Versionen & Wiederherstellung“):** Einzelne Songs, `lights.json`, `scenes.json` oder komplette Stände zurückholen. Vor dem Zurückschreiben sichert StageSync automatisch den aktuellen Stand unter `%APPDATA%\StageSync\RestoreSafetyBackup\`.
5. **Offline Backup-PC Update per USB (`v1.1.0`):** USB-Stick / USB-SSD am Backup-PC anstecken und in Karte 2 auf **`Vom USB auf diesen PC syncen...`** (oder im Tab 2 auf **`Ganzen Snapshot auf PC syncen...`**) klicken. StageSync erkennt das Medium automatisch, zeigt die Diff-Vorschau an, sichert überschriebene/gelöschte Dateien vorab in `RestoreSafetyBackup` und lässt die lokale `StagePlayerPro App-Config` unangetastet.
