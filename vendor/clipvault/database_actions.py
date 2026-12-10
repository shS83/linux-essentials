"""Additional PostgreSQL operations for ClipVault's GUI.

Uses the same connection configuration as the existing database.py module.
The original database.py file does not need to be replaced.
"""

import psycopg
from database import CONNINFO
from media_store import MediaFile, remove_media


def ensure_media_schema() -> None:
    """Create the attachment table for existing ClipVault databases."""
    with psycopg.connect(CONNINFO) as conn:
        conn.execute(
            """
            CREATE TABLE IF NOT EXISTS public.clipboard_media (
                id BIGSERIAL PRIMARY KEY,
                entry_id BIGINT NOT NULL
                    REFERENCES public.clipboard(id) ON DELETE CASCADE,
                media_path TEXT NOT NULL,
                mime_type TEXT NOT NULL,
                original_name TEXT NOT NULL,
                size_bytes BIGINT NOT NULL CHECK (size_bytes >= 0),
                created_at TIMESTAMPTZ NOT NULL DEFAULT NOW()
            )
            """
        )
        conn.execute(
            """
            CREATE INDEX IF NOT EXISTS clipboard_media_entry_id_idx
            ON public.clipboard_media (entry_id)
            """
        )


def save_clipboard_with_media(content: str, files: tuple[MediaFile, ...]) -> int:
    """Create one clipboard entry and attach its persisted media files."""
    if not files:
        raise ValueError("at least one media file is required")
    ensure_media_schema()
    with psycopg.connect(CONNINFO) as conn:
        entry_id = conn.execute(
            "INSERT INTO public.clipboard (content) VALUES (%s) RETURNING id",
            (content,),
        ).fetchone()[0]
        conn.executemany(
            """
            INSERT INTO public.clipboard_media
                (entry_id, media_path, mime_type, original_name, size_bytes)
            VALUES (%s, %s, %s, %s, %s)
            """,
            [
                (entry_id, item.path, item.mime_type, item.original_name, item.size_bytes)
                for item in files
            ],
        )
    return int(entry_id)


def get_history_with_media(limit: int = 20):
    """Return recent entries with all attached media files."""
    if not 1 <= limit <= 1000:
        raise ValueError("Invalid history limit")
    ensure_media_schema()
    with psycopg.connect(CONNINFO) as conn:
        rows = conn.execute(
            """
            WITH recent AS (
                SELECT id, content, created_at
                FROM public.clipboard
                ORDER BY created_at DESC
                LIMIT %s
            )
            SELECT recent.id, recent.content, recent.created_at,
                   media.media_path, media.mime_type,
                   media.original_name, media.size_bytes
            FROM recent
            LEFT JOIN public.clipboard_media AS media
              ON media.entry_id = recent.id
            ORDER BY recent.created_at DESC, media.id
            """,
            (limit,),
        ).fetchall()

    entries: dict[int, dict] = {}
    for entry_id, content, created_at, path, mime_type, name, size in rows:
        entry = entries.setdefault(
            int(entry_id),
            {"content": content, "created_at": created_at, "media": []},
        )
        if path is not None:
            entry["media"].append(MediaFile(path, mime_type, name, int(size)))
    return [
        (entry_id, entry["content"], entry["created_at"], tuple(entry["media"]))
        for entry_id, entry in entries.items()
    ]


def delete_clipboard(entry_id: int) -> bool:
    """Permanently delete one row by its numeric ID. Returns True if deleted."""
    if not isinstance(entry_id, int) or entry_id <= 0:
        raise ValueError("entry_id must be a positive integer")

    ensure_media_schema()
    with psycopg.connect(CONNINFO) as conn:
        media_rows = conn.execute(
            "SELECT media_path, mime_type, original_name, size_bytes "
            "FROM public.clipboard_media WHERE entry_id = %s",
            (entry_id,),
        ).fetchall()
        row = conn.execute(
            "DELETE FROM clipboard WHERE id = %s RETURNING id",
            (entry_id,),
        ).fetchone()
    if row is not None:
        remove_media(
            [MediaFile(path, mime_type, name, int(size)) for path, mime_type, name, size in media_rows]
        )
    return row is not None
