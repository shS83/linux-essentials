"""Persistent media files and their database metadata."""

from __future__ import annotations

import mimetypes
import shutil
import uuid
from dataclasses import dataclass
from pathlib import Path

from clipboard_capture import ClipboardItem


@dataclass(frozen=True)
class MediaFile:
    path: str
    mime_type: str
    original_name: str
    size_bytes: int


def store_media(items: tuple[ClipboardItem, ...], app_dir: Path) -> tuple[MediaFile, ...]:
    media_dir = app_dir / "media"
    media_dir.mkdir(parents=True, exist_ok=True)
    saved: list[MediaFile] = []
    try:
        for item in items:
            original_name = Path(item.name).name or "clipboard-media"
            extension = Path(original_name).suffix
            if not extension:
                extension = mimetypes.guess_extension(item.mime_type) or ".bin"
            if not extension.startswith(".") or len(extension) > 16:
                extension = ".bin"

            destination = media_dir / f"{uuid.uuid4().hex}{extension.lower()}"
            if item.source_path is not None:
                shutil.copyfile(item.source_path, destination)
            elif item.data is not None:
                destination.write_bytes(item.data)
            else:
                continue

            saved.append(
                MediaFile(
                    path=str(destination.resolve()),
                    mime_type=item.mime_type,
                    original_name=original_name,
                    size_bytes=destination.stat().st_size,
                )
            )
    except Exception:
        remove_media(saved)
        raise
    return tuple(saved)


def remove_media(items: tuple[MediaFile, ...] | list[MediaFile]) -> None:
    for item in items:
        path = Path(item.path)
        if path.parent.name != "media" or len(path.stem) != 32:
            continue
        try:
            path.unlink(missing_ok=True)
        except OSError:
            continue
