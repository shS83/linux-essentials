import psycopg
from pathlib import Path


CONNINFO = "dbname=clipvault user=clipvault host=localhost"
MEDIA_DIR = Path(__file__).resolve().parent / "media"


def ensure_media_schema() -> None:
    """Add optional media metadata to existing clipboard tables."""
    with psycopg.connect(CONNINFO) as conn:
        conn.execute("ALTER TABLE clipboard ADD COLUMN IF NOT EXISTS media_path TEXT")
        conn.execute("ALTER TABLE clipboard ADD COLUMN IF NOT EXISTS media_type TEXT")


def save_clipboard(content: str, media_type: str | None = None) -> int:
    """Tallentaa sisällön ja palauttaa tietueen ID:n."""
    with psycopg.connect(CONNINFO) as conn:
        result = conn.execute(
            """
            INSERT INTO clipboard (content, media_type)
            VALUES (%s, %s)
            RETURNING id
            """,
            (content, media_type),
        )

        return result.fetchone()[0]


def save_media_clipboard(content: str, media_path: str, media_type: str) -> int:
    with psycopg.connect(CONNINFO) as conn:
        row = conn.execute(
            "INSERT INTO clipboard (content, media_path, media_type) VALUES (%s, %s, %s) RETURNING id",
            (content, media_path, media_type),
        ).fetchone()
        return row[0]


def get_history(limit: int = 20):
    """Hakee viimeisimmät leikepöytämerkinnät."""
    if not 1 <= limit <= 1000:
        raise ValueError("Invalid history limit")

    with psycopg.connect(CONNINFO) as conn:
        return conn.execute(
            """
            SELECT id, content, created_at, media_path, media_type
            FROM clipboard
            ORDER BY created_at DESC
            LIMIT %s
            """,
            (limit,),
        ).fetchall()
