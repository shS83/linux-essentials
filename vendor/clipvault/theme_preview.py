#!/usr/bin/env python3
"""Selaa asennettuja Pygments-teemoja terminaalissa."""

import argparse
from math import ceil

from pygments import highlight
from pygments.formatters import Terminal256Formatter
from pygments.lexers import get_lexer_by_name
from pygments.styles import get_all_styles


SAMPLES = {
    "python": '''#!/usr/bin/env python3
from pathlib import Path


def scan_files(directory: Path, extension: str = ".py") -> list[Path]:
    files = [p for p in directory.rglob("*") if p.suffix == extension]
    return sorted(files, key=lambda p: p.name)


if __name__ == "__main__":
    print(f"Found: {len(scan_files(Path('.')))}")
''',
    "bash": r'''#!/usr/bin/env bash
copy() {
    local data
    data=$(printf '%s' "$1" | base64 -w0)
    printf '\e]52;c;%s\a' "$data"
}

if [[ -n $WAYLAND_DISPLAY ]]; then
    printf 'Wayland detected\n'
fi
''',
}


def main() -> None:
    parser = argparse.ArgumentParser(description="Pygments-teemojen esikatselu")
    parser.add_argument("--lang", choices=SAMPLES, default="python",
                        help="Esimerkkikielen valinta (oletus: python)")
    parser.add_argument("--page-size", type=int, default=5,
                        help="Teemoja sivulla (oletus: 5)")
    args = parser.parse_args()
    if args.page_size < 1:
        parser.error("--page-size on oltava vähintään 1")

    styles = sorted(set(get_all_styles()))
    lexer = get_lexer_by_name(args.lang)
    pages = ceil(len(styles) / args.page_size)
    page = 0

    try:
        while True:
            print(f"\nPYGMENTS THEME PREVIEW — {args.lang.upper()} "
                  f"— sivu {page + 1}/{pages}\n")

            start = page * args.page_size
            for index in range(start, min(start + args.page_size, len(styles))):
                name = styles[index]
                print(f"{'─' * 55}\n[{index + 1}] {name}\n")
                formatter = Terminal256Formatter(style=name)
                print(highlight(SAMPLES[args.lang], lexer, formatter), end="")

            choice = input("\nEnter/n = seuraava | p = edellinen | "
                           "numero = valitse | q = lopeta: ").strip().lower()
            if choice == "q":
                break
            if choice in {"", "n"}:
                page = min(page + 1, pages - 1)
            elif choice == "p":
                page = max(page - 1, 0)
            elif choice.isdecimal() and 1 <= int(choice) <= len(styles):
                name = styles[int(choice) - 1]
                print(f"\nValittu teema: {name}")
                print(f'Terminal256Formatter(style="{name}")')
                break
            else:
                print("Tuntematon valinta.")
    except (EOFError, KeyboardInterrupt):
        print("\nEsikatselu suljettu.")


if __name__ == "__main__":
    main()
