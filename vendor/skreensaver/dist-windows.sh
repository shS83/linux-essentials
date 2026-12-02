#!/bin/bash
windeployqt6 --release --compiler-runtime \
    --no-translations dist-windows/skreensaver.exe

while true; do
    copied=0

    while IFS= read -r dll; do
        name=$(basename "$dll")

        if [[ ! -f "dist-windows/$name" ]]; then
            cp "$dll" dist-windows/
            echo "Copied: $name"
            copied=1
        fi
    done < <(
        find dist-windows -type f \
            \( -iname '*.dll' -o -iname '*.exe' \) \
            -exec ldd {} \; 2>/dev/null |
        awk '$3 ~ /^\/ucrt64\/bin\// {print $3}' |
        sort -u
    )

    [[ $copied -eq 0 ]] && break
done

