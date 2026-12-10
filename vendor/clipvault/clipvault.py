import time
from pathlib import Path

from clipboard_capture import ClipboardSnapshot, read_clipboard_snapshot, snapshot_digest
from database import save_clipboard
from database_actions import save_clipboard_with_media
from media_store import remove_media, store_media
from security import is_secret
from syntax import colorize


def process_clipboard(content: str) -> bool:
    if not content.strip():
        return False

    if is_secret(content):
        print("\033[1;31m[REDACTED]\033[0m")
        return False

    row_id = save_clipboard(content)

    print(f"\033[1;34mClipvault: \033[1;32mSaved entry \033[1;36m#{row_id}\033[0m")

    print(colorize(content, theme="material"), end="")

    return True


def process_snapshot(snapshot: ClipboardSnapshot) -> bool:
    text = snapshot.text or ""
    if text.strip() and is_secret(text):
        print("\033[1;31m[REDACTED]\033[0m")
        return False
    if not snapshot.media:
        return process_clipboard(text)

    names = ", ".join(item.name for item in snapshot.media)
    content = text if text.strip() else f"[Media] {names}"
    files = store_media(snapshot.media, Path(__file__).resolve().parent)
    try:
        row_id = save_clipboard_with_media(content, files)
    except Exception:
        remove_media(files)
        raise

    print(f"\033[1;34mClipvault: \033[1;32mSaved entry \033[1;36m#{row_id}\033[0m")
    for item in files:
        print(f"  {item.mime_type}: {item.original_name} -> {item.path}")
    if text.strip():
        print(colorize(text, theme="material"), end="")
    return True


def get_clipboard() -> str | None:
    """Compatibility helper returning only plain text from the clipboard."""
    snapshot = read_clipboard_snapshot()
    return snapshot.text if snapshot is not None else None


def main():
    previous_hash = None

    try:
        while True:
            snapshot = read_clipboard_snapshot()
            if snapshot is None:
                time.sleep(0.5)
                continue
            current_hash = snapshot_digest(snapshot)

            if current_hash != previous_hash:
                try:
                    process_snapshot(snapshot)
                except Exception as exc:
                    print(f"Clipvault: clipboard capture failed ({type(exc).__name__})")
                previous_hash = current_hash

            time.sleep(0.5)

    except KeyboardInterrupt:
        print("\nClipvault stopped.")

if __name__ == "__main__":
    main()
