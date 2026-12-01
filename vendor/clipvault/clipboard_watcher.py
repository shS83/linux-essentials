"""Emit each Wayland clipboard change as one JSON line for the GUI."""

import json
import subprocess
import sys


def run(*args: str) -> bytes:
    return subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, check=False).stdout


def main() -> None:
    types = {
        value.strip().casefold(): value.strip()
        for value in run("wl-paste", "--list-types").decode("ascii", "ignore").splitlines()
        if value.strip()
    }
    for mime, kind in (
        ("image/png", "image"),
        ("image/jpeg", "image"),
        ("text/uri-list", "uri"),
        ("text/plain;charset=utf-8", "text"),
        ("text/plain;charset=utf8", "text"),
        ("text/plain", "text"),
        ("UTF8_STRING", "text"),
        ("utf8_string", "text"),
    ):
        actual_mime = types.get(mime.casefold())
        if actual_mime is None:
            continue
        data = run("wl-paste", "--no-newline", "--type", actual_mime)
        print(json.dumps({"kind": kind, "data": data.hex()}), flush=True)
        return
    print(json.dumps({"kind": "unsupported", "data": ""}), flush=True)


if __name__ == "__main__":
    main()
