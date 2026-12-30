#!/bin/sh
set -eu
tests=$(dirname "$0")
patches="$tests/patches/mon-input"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

echo "[1/3] Checking the SDL2 profiler"
patch --dry-run -F0 -p1 < "$patches/sdl-profile.patch"
echo "[2/3] Applying the drive patch in the integration build"
sed -n '/^void drive_cycle_hook(void)/,/^}/p' src/drive/drive.c > "$tmp/original.inc"
patch -F0 -p1 < "$patches/drive-cycle.patch"
sed -n '/^int drive_cycle_count =/,/^void drive_cycle_dispatch(void)/p
        /^void drive_cycle_dispatch(void)/,/^}/ { /^void drive_cycle_dispatch(void)/!p; }' \
    src/drive/drive.c > "$tmp/candidate.inc"
sed -n '/^static inline void drive_cycle_hook(void)/,/^}/p' src/drive/drive.h > "$tmp/hook.inc"
sed -n '/^static int set_drive_idling_method(/,/^}/p' src/drive/drive-resources.c >> "$tmp/candidate.inc"
echo "[3/3] Comparing drive execution and rotation traces"
cc -std=c99 -Wall -Wextra -Werror -I"$tmp" "$tests/test-drive-cycle.c" -o "$tmp/test"
"$tmp/test"
