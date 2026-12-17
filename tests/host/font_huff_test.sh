#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The image's faces Huffman-coded (LOOM-8 sm B2b, upstream fm1-loom 47c571e): every glyph of every face drawn by
# app/gfx_loom.c's loom_text from both codings, compared pixel by pixel (tests/host/font_huff_test.c). The font
# toolchain pinned as for the build (tools/font_env.py: the venv's Pillow / FreeType / raqm / HarfBuzz)
#   tests/host/font_huff_test.sh
set -e
cd "$(dirname "$0")/../.."
CC="${CC:-cc}"
PY="${PYTHON:-python3}"
mkdir -p build/gen build/host
"$PY" tools/font_env.py
"$PY" tools/gen_mods.py build/gen/mods.h
"$PY" tools/gen_font.py build/gen/loom_font.h > /dev/null
"$PY" tests/host/font_pair.py build/host/font_pair.h
$CC -std=c99 -O1 -Wall -Wextra -Werror -Wno-unused-function -Wno-unused-variable -DPLAT_HOST -DPLAT_WEB \
    -Iapp -Ibase/include -Ibuild/gen -Ibuild/host -o build/host/font_huff_test tests/host/font_huff_test.c
build/host/font_huff_test
