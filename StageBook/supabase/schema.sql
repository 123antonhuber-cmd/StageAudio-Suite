-- StageBook Cloud-Sync Schema (Supabase EU Frankfurt, idempotent)
-- Im Supabase SQL Editor ausführen.

-- 1. Mitgliedschaftstabelle (Zuordnung Supabase-User -> Band-Workspace)
CREATE TABLE IF NOT EXISTS public.stagebook_members (
  workspace_id TEXT NOT NULL,
  user_id UUID NOT NULL REFERENCES auth.users(id) ON DELETE CASCADE,
  role TEXT NOT NULL DEFAULT 'member',
  created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
  PRIMARY KEY (workspace_id, user_id)
);

ALTER TABLE public.stagebook_members ENABLE ROW LEVEL SECURITY;

-- Hilfsfunktion für RLS
CREATE OR REPLACE FUNCTION public.is_stagebook_member(target_workspace TEXT)
RETURNS BOOLEAN
LANGUAGE sql
SECURITY DEFINER
STABLE
AS $$
  SELECT EXISTS (
    SELECT 1
    FROM public.stagebook_members m
    WHERE m.workspace_id = target_workspace
      AND m.user_id = auth.uid()
  );
$$;

DROP POLICY IF EXISTS "Members can view own workspace memberships" ON public.stagebook_members;
CREATE POLICY "Members can view own workspace memberships"
  ON public.stagebook_members
  FOR SELECT
  USING (user_id = auth.uid());

-- 2. Generische Delta-Sync-Tabelle für Songs, Setlists, Dokumente, MIDI/OSC, Master-Daten & UserSongSettings
CREATE TABLE IF NOT EXISTS public.stagebook_records (
  workspace_id TEXT NOT NULL,
  entity_type TEXT NOT NULL,
  entity_id TEXT NOT NULL,
  payload JSONB NOT NULL,
  updated_at TIMESTAMPTZ NOT NULL DEFAULT now(),
  updated_by TEXT NOT NULL DEFAULT '',
  deleted_at TIMESTAMPTZ NULL,
  PRIMARY KEY (workspace_id, entity_type, entity_id)
);

CREATE INDEX IF NOT EXISTS idx_stagebook_records_ws_updated
  ON public.stagebook_records (workspace_id, updated_at);

ALTER TABLE public.stagebook_records ENABLE ROW LEVEL SECURITY;

DROP POLICY IF EXISTS "Members read stagebook_records" ON public.stagebook_records;
CREATE POLICY "Members read stagebook_records"
  ON public.stagebook_records
  FOR SELECT
  USING (public.is_stagebook_member(workspace_id));

DROP POLICY IF EXISTS "Members insert stagebook_records" ON public.stagebook_records;
CREATE POLICY "Members insert stagebook_records"
  ON public.stagebook_records
  FOR INSERT
  WITH CHECK (public.is_stagebook_member(workspace_id));

DROP POLICY IF EXISTS "Members update stagebook_records" ON public.stagebook_records;
CREATE POLICY "Members update stagebook_records"
  ON public.stagebook_records
  FOR UPDATE
  USING (public.is_stagebook_member(workspace_id))
  WITH CHECK (public.is_stagebook_member(workspace_id));

DROP POLICY IF EXISTS "Members delete stagebook_records" ON public.stagebook_records;
CREATE POLICY "Members delete stagebook_records"
  ON public.stagebook_records
  FOR DELETE
  USING (public.is_stagebook_member(workspace_id));

-- 3. Privater Storage-Bucket für SHA-256-deduplizierte Dokumente (PDF/JPG/TXT)
INSERT INTO storage.buckets (id, name, public)
VALUES ('stagebook-assets', 'stagebook-assets', false)
ON CONFLICT (id) DO NOTHING;

DROP POLICY IF EXISTS "Members read stagebook assets" ON storage.objects;
CREATE POLICY "Members read stagebook assets"
  ON storage.objects
  FOR SELECT
  USING (
    bucket_id = 'stagebook-assets'
    AND public.is_stagebook_member(split_part(name, '/', 1))
  );

DROP POLICY IF EXISTS "Members insert stagebook assets" ON storage.objects;
CREATE POLICY "Members insert stagebook assets"
  ON storage.objects
  FOR INSERT
  WITH CHECK (
    bucket_id = 'stagebook-assets'
    AND public.is_stagebook_member(split_part(name, '/', 1))
  );

DROP POLICY IF EXISTS "Members update stagebook assets" ON storage.objects;
CREATE POLICY "Members update stagebook assets"
  ON storage.objects
  FOR UPDATE
  USING (
    bucket_id = 'stagebook-assets'
    AND public.is_stagebook_member(split_part(name, '/', 1))
  )
  WITH CHECK (
    bucket_id = 'stagebook-assets'
    AND public.is_stagebook_member(split_part(name, '/', 1))
  );

DROP POLICY IF EXISTS "Members delete stagebook assets" ON storage.objects;
CREATE POLICY "Members delete stagebook assets"
  ON storage.objects
  FOR DELETE
  USING (
    bucket_id = 'stagebook-assets'
    AND public.is_stagebook_member(split_part(name, '/', 1))
  );

-- Beispiel zum Freischalten eines Bandmitglieds (UUID aus Authentication -> Users kopieren):
-- INSERT INTO public.stagebook_members (workspace_id, user_id, role)
-- VALUES ('sound-celebration', '<USER-UUID>', 'admin');
