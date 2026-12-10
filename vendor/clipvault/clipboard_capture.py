"""Read text and media offered by the Linux clipboard."""

from __future__ import annotations

import hashlib
import mimetypes
import os
import shutil
import subprocess
from dataclasses import dataclass
from pathlib import Path
from urllib.parse import unquote, urlsplit


@dataclass(frozen=True)
class ClipboardItem:
    mime_type: str
    name: str
    source_path: Path | None = None
    data: bytes | None = None


@dataclass(frozen=True)
class ClipboardSnapshot:
    text: str | None
    media: tuple[ClipboardItem, ...]


def _clipboard_commands():
    if os.environ.get("WAYLAND_DISPLAY") and shutil.which("wl-paste"):
        return (
            ["wl-paste", "--list-types"],
            lambda mime: ["wl-paste", "--no-newline", "--type", mime],
        )
    if os.environ.get("DISPLAY") and shutil.which("xclip"):
        return (
            ["xclip", "-selection", "clipboard", "-o", "-t", "TARGETS"],
            lambda mime: ["xclip", "-selection", "clipboard", "-o", "-t", mime],
        )
    raise RuntimeError("Clipboard backend unavailable")


def _read_target(reader, mime: str) -> bytes | None:
    try:
        return subprocess.check_output(reader(mime), stderr=subprocess.DEVNULL)
    except (OSError, subprocess.CalledProcessError):
        return None


def _local_files(uri_data: bytes) -> list[Path]:
    try:
        lines = uri_data.decode("utf-8").splitlines()
    except UnicodeDecodeError:
        return []

    files: list[Path] = []
    seen: set[Path] = set()
    for line in lines:
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        parsed = urlsplit(line)
        if parsed.scheme != "file" or parsed.netloc not in ("", "localhost"):
            continue
        try:
            path = Path(unquote(parsed.path)).resolve(strict=True)
            if path.is_file() and path not in seen:
                files.append(path)
                seen.add(path)
        except (OSError, RuntimeError):
            continue
    return files


def _preferred_mime(available: dict[str, str], preferences: tuple[str, ...]) -> str | None:
    return next((available[item] for item in preferences if item in available), None)


def read_clipboard_snapshot() -> ClipboardSnapshot | None:
    list_command, reader = _clipboard_commands()
    try:
        raw_types = subprocess.check_output(
            list_command, stderr=subprocess.DEVNULL
        ).decode("ascii", errors="ignore")
    except (OSError, subprocess.CalledProcessError):
        return None

    available = {
        mime.strip().casefold(): mime.strip()
        for mime in raw_types.splitlines()
        if mime.strip()
    }
    text_mime = _preferred_mime(
        available,
        ("text/plain;charset=utf-8", "text/plain;charset=utf8", "text/plain", "utf8_string"),
    )
    text: str | None = None
    if text_mime:
        data = _read_target(reader, text_mime)
        if data is not None:
            try:
                text = data.decode("utf-8")
            except UnicodeDecodeError:
                text = None

    media: list[ClipboardItem] = []
    uri_mime = available.get("text/uri-list")
    if uri_mime:
        uri_data = _read_target(reader, uri_mime)
        if uri_data is not None:
            for path in _local_files(uri_data):
                mime_type = mimetypes.guess_type(path.name)[0] or "application/octet-stream"
                media.append(ClipboardItem(mime_type=mime_type, name=path.name, source_path=path))

    # File managers often advertise image/video/audio conversions as well as
    # text/uri-list. Prefer the copied files so each file is stored only once.
    if not media:
        media_preferences = (
            ("image/png", "image/jpeg", "image/webp", "image/gif", "image/bmp", "image/svg+xml"),
            ("video/mp4", "video/webm", "video/quicktime", "video/x-matroska"),
            ("audio/mpeg", "audio/ogg", "audio/wav", "audio/flac", "audio/mp4"),
        )
        for preferences in media_preferences:
            mime = _preferred_mime(available, preferences)
            if mime is None:
                major = preferences[0].split("/", 1)[0] + "/"
                mime = next(
                    (value for key, value in available.items() if key.startswith(major)),
                    None,
                )
            if mime is None:
                continue
            data = _read_target(reader, mime)
            if data is None:
                continue
            suffix = mimetypes.guess_extension(mime) or ".bin"
            media.append(
                ClipboardItem(
                    mime_type=mime,
                    name=f"clipboard-{mime.split('/', 1)[0]}{suffix}",
                    data=data,
                )
            )

    if media and text:
        text_lines = [line.strip() for line in text.splitlines() if line.strip()]
        media_names = {item.name.casefold() for item in media}
        if text_lines and all(
            line.casefold().startswith("file://")
            or Path(line).name.casefold() in media_names
            for line in text_lines
        ):
            text = None

    if text is None and not media:
        return None
    return ClipboardSnapshot(text=text, media=tuple(media))


def snapshot_digest(snapshot: ClipboardSnapshot) -> bytes:
    digest = hashlib.sha256()
    digest.update((snapshot.text or "").encode("utf-8"))
    for item in snapshot.media:
        digest.update(b"\0")
        digest.update(item.mime_type.encode("utf-8", errors="replace"))
        digest.update(b"\0")
        digest.update(item.name.encode("utf-8", errors="replace"))
        if item.source_path is not None:
            try:
                info = item.source_path.stat()
                digest.update(str(item.source_path).encode("utf-8", errors="replace"))
                digest.update(f"{info.st_size}:{info.st_mtime_ns}".encode("ascii"))
            except OSError:
                digest.update(str(item.source_path).encode("utf-8", errors="replace"))
        elif item.data is not None:
            digest.update(hashlib.sha256(item.data).digest())
    return digest.digest()
