#!/usr/bin/env bash
set -euo pipefail

patches="$(cd "$(dirname "$0")" && pwd)/patches"
test -f src/monitor/Makefile.am && test -d src/revice/libs || {
    echo "Run from a VICE source root with revice at src/revice" >&2
    exit 1
}

profile=3.10
if [[ -f src/monitor/mon_input.h ]]; then
    profile=mon-input
fi
series=("$patches/common.patch" "$patches/$profile/monitor.patch")
# git apply skips paths outside the current subdirectory of an enclosing repo.
apply=(git apply)
if root=$(git rev-parse --show-toplevel 2>/dev/null); then
    prefix=$(git rev-parse --show-prefix)
    apply=(git -C "$root" apply --directory="${prefix%/}")
fi

echo "[1/2] Checking VICE wiring ($profile)"
if "${apply[@]}" --reverse --check "${series[@]}" 2>/dev/null; then
    echo "Already wired"
else
    "${apply[@]}" --check "${series[@]}"
    "${apply[@]}" "${series[@]}"
fi
echo "[2/2] Regenerating monitor sources on next build"
rm -f src/monitor/{mon_lex.c,mon_parse.c,mon_parse.h}
