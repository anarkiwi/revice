#!/bin/sh
set -eu
tests=$(dirname "$0")
gtk=src/arch/gtk3
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

echo "[1/2] Applying texture patch to an isolated renderer"
patch -F0 -s -o "$tmp/renderer.c" "$gtk/opengl_renderer.c" \
    < "$tests/patches/mon-input/texture-reuse.patch"
sed -n '/GLuint current_frame_texture;/,/unsigned int previous_frame_height;/p' \
    "$gtk/opengl_renderer.h" > "$tmp/fields.inc"
sed -n '/^    context->current_frame_width =/,/glGenTextures(1, &context->previous_frame_texture);/p' \
    "$tmp/renderer.c" > "$tmp/init.inc"
sed -n '/^static void update_frame_textures(/,/^}/p' "$tmp/renderer.c" > "$tmp/upload.inc"

echo "[2/2] Checking texture allocation and RGBA readback with Mesa"
cc -std=c99 -Wall -Wextra -Werror -I"$tmp" -I"$gtk" "$tests/test-texture.c" -lOSMesa -o "$tmp/test"
"$tmp/test"
