# Changelog — StageSync

Alle relevanten Änderungen für die Produktiv-Veröffentlichung von **StageSync**.

## [1.1.0] – 2026-12-23
### Neu
- **Offline Backup-PC Sync per USB-Medium (`Vom USB auf diesen PC syncen...`):** Aktualisiert einen Backup-PC komplett ohne LAN-Freigabe direkt aus dem neuesten Snapshot eines angesteckten StageSync-USB-Sticks / einer USB-SSD.
- **Snapshot-Auswahl im Tab „2. Versionen & Wiederherstellung“:** Mit **`Ganzen Snapshot auf PC syncen...`** kann auch gezielt ein älterer vollständiger USB-Snapshot auf den lokalen PC eingespielt werden.
- **Automatische USB-Medium-Erkennung auf neuen Backup-PCs:** Erkennt angesteckte StageSync-Medien über `.stagesync_usb_locator.json` / `.stagesync_target.json` bzw. `Snapshots\`, auch wenn auf dem Backup-PC zuvor noch keine GUID hinterlegt war.
- **Volles Sicherheitsnetz:** Zeigt vor dem Einspielen die gewohnte Diff-Vorschau (`NEU`, `GEÄNDERT`, `GELÖSCHT`), sichert überschriebene/gelöschte Dateien vorher atomar unter `%APPDATA%\StageSync\RestoreSafetyBackup\` und schützt die lokale `StagePlayerPro App-Config` (`forbidOnBackupPc`).

## [1.0.0] – 2026-12-14
### Release-Bereitschaft
- Erster offizieller Produktiv-Release (`v1.0.0`) von **StageSync**.
- Einheitliches **StageAudio**-Sync-Icon (Smaragdgrün, `.ico` / `.png`) für Windows Explorer, Taskleiste, Startmenü und Installer.
- Windows-Installer (`StageSync_Setup_v1.0.0.exe`) und portables Release-Paket (`StageSync_v1.0.0_Windows_Portable.zip`).
- Deutsche Schnellstart-Anleitung unter `docs/SCHNELLSTART.md`.

### Funktionsumfang
- 3-2-1-Datensicherung und Live-Synchronisation für **StagePlayer**, **StagePlayer Pro** (`stageplayer_library.json`, `beats.json`, `lights.json`, `wing.json`) und **StageLight** (`config/`).
- **Ziel 1 (Backup-PC / LAN):** 1:1-Live-Spiegel ohne Überschreiben der lokalen Geräte-`config.json`, mit automatischer Änderungshistorie unter `_StageSync_History\`.
- **Ziel 2 (Externe USB-SSD):** Automatische Laufwerkserkennung über `.stagesync_target.json` (unabhängig vom Laufwerksbuchstaben) und speichersparende **NTFS-Hardlink-Snapshots** unter `Snapshots\`.
- **Ziel 3 (Cloud-Ordner):** `Current\` + kompakte `History\` sowie Hintergrund-Check auf aktive Cloud-Clients.
- Vorherige **Diff-Vorschau** (`NEU`, `GEÄNDERT`, `GELÖSCHT`), **SHA-256-Tiefenprüfung** und **1-Klick-Wiederherstellung** inkl. lokalem Sicherheitsbackup (`%APPDATA%\StageSync\RestoreSafetyBackup\`).
