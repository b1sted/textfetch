#!/bin/sh
# SPDX-License-Identifier: MIT
#
# Mechanical style checks that do not require clang tooling. POSIX sh only.

set -eu

fail=0

files=$(find include src tests -type f \( -name '*.c' -o -name '*.h' \) 2>/dev/null |
    LC_ALL=C sort)

if [ -z "$files" ]; then
    echo "style-check: no C sources or headers found" >&2
    exit 1
fi

license=${SPDX_LICENSE:-MIT}
spdx="/* SPDX-License-Identifier: $license */"
for f in $files; do
    if [ "$(sed -n '1p' "$f")" != "$spdx" ]; then
        echo "style-check: $f:1: first line must be '$spdx'" >&2
        fail=1
    fi
done

for f in $files; do
    case $f in
    *.h) ;;
    *) continue ;;
    esac

    if grep -nE '^[[:space:]]*#[[:space:]]*pragma[[:space:]]+once([[:space:]]|$)' "$f" \
        >/dev/null; then
        echo "style-check: $f: '#pragma once' is forbidden; use include guards" >&2
        fail=1
    fi

    if ! grep -qE '^[[:space:]]*#[[:space:]]*ifndef[[:space:]]+[A-Za-z0-9_]+' "$f"; then
        echo "style-check: $f: missing '#ifndef' include guard" >&2
        fail=1
    fi
done

if [ "$fail" -ne 0 ]; then
    exit 1
fi

echo "style-check: ok"
