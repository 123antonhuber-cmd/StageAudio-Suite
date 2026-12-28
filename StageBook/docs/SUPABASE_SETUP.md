# Supabase Cloud-Sync Einrichtung (EU Frankfurt, Free-Tier)

Mit dieser 5-Minuten-Anleitung verbindest du alle 5 Band-iPads (und deinen Mac) über deinen eigenen kostenlosen **Supabase EU-Frankfurt**-Account. StageBook bleibt dabei vollständig **offline-first** — auf der Bühne ist kein Internet erforderlich.

## 1. Projekt anlegen
1. Melde dich auf https://supabase.com an und erstelle ein neues Projekt.
2. **Region:** `Central EU (Frankfurt)` wählen (DSGVO / niedrige Latenz).
3. Starkes Datenbank-Passwort vergeben und warten, bis das Projekt bereit ist.

## 2. Datenbank-Schema & Storage-Bucket einrichten
1. Öffne links **SQL Editor** → **New query**.
2. Kopiere den gesamten Inhalt der Datei `StageBook/supabase/schema.sql` hinein.
3. Klicke auf **Run**.
   - Erstellt die Tabellen `stagebook_members` und `stagebook_records` mit Row Level Security (`is_stagebook_member`).
   - Erstellt den privaten Bucket `stagebook-assets` (SHA-256-Deduplizierung, ca. 135 MB für eure Band-PDFs → passt locker in den Free-Tier).

## 3. Die 5 Band-Logins anlegen
1. Öffne links **Authentication** → **Users** → **Add user** → **Create new user**.
2. Lege für jedes Bandmitglied (`Bianca`, `Fuegi`, `Kessy`, `toni`, `Wolfi`) einen eigenen E-Mail/Passwort-Login an (`Auto Confirm User` aktivieren).
3. Kopiere die jeweilige **User UID** und trage alle 5 Mitglieder im **SQL Editor** in den Workspace `sound-celebration` ein:

```sql
INSERT INTO public.stagebook_members (workspace_id, user_id, role) VALUES
  ('sound-celebration', '<UID-Bianca>', 'admin'),
  ('sound-celebration', '<UID-Fuegi>', 'admin'),
  ('sound-celebration', '<UID-Kessy>', 'admin'),
  ('sound-celebration', '<UID-toni>', 'admin'),
  ('sound-celebration', '<UID-Wolfi>', 'admin')
ON CONFLICT DO NOTHING;
```

## 4. Zugangsdaten in StageBook eintragen
1. Öffne in Supabase **Project Settings** → **API** und kopiere:
   - **Project URL** (z. B. `https://xyz.supabase.co`)
   - **anon public key** (nur der öffentliche Client-Key — **niemals** den `service_role`-Key in die App eintragen!)
2. Öffne in StageBook: **Menü → Backup & Import** (Tab *Sync & Backup*).
3. Trage **Supabase URL**, **Anon Key** und **Workspace** (`sound-celebration`) ein.
4. Melde dich mit der persönlichen Bandmitglied-E-Mail und Passwort an.
5. Klicke auf **Verbindung testen** und anschließend auf **Jetzt synchronisieren**.

> **Sicherheitshinweis:** Das Passwort wird niemals gespeichert; auf dem Gerät liegt nur die ablaufende Session in `cloud_sync_session.json` (außerhalb von Backups und Git). Gleichzeitige Änderungen auf zwei Geräten werden automatisch als **Konfliktkopie** gesichert — es geht nichts verloren.
