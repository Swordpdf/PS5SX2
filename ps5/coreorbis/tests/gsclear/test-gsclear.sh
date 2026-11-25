#!/usr/bin/env bash
# PS5 port host test (2026-11-25, AI-assisted): the block-by-block GS memory clear against the per-pixel one it replaces
# (test_gsclear.cpp, GS/Renderers/HW/GSClearRect.h).
#
#   ps5/coreorbis/tests/gsclear/test-gsclear.sh
#
# Copyright (C) 2026 swordpdf
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
root=$(cd -- "$here/../../../.." && pwd)
work=${GSCLEAR_TEST_DIR:-$here/obj}
CXX=${CXX:-g++}
mkdir -p "$work"
flags=(-std=c++20 -O2 -g -mavx2 -mbmi2 -Wall -Wno-unused-function -Wno-attributes -I"$root/ps5/coreorbis/tests/swjit/stub"
  -I"$root/pcsx2" -I"$root" -I"$root/3rdparty/fmt/include" -I"$root/3rdparty/include" -I"$root/3rdparty/xbyak"
  -I"$root/3rdparty/fast_float/include")
"$CXX" "${flags[@]}" "$here/test_gsclear.cpp" "$root/pcsx2/GS/GSTables.cpp" -o "$work/test_gsclear"
"$work/test_gsclear"
