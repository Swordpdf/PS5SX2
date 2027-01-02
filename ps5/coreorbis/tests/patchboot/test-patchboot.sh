#!/usr/bin/env bash
# PS5SX2 2.64 (AI-assisted): no patch is written before the game's ELF runs (patchboot_test.cpp), with the real pcsx2/Patch.cpp.
#   ps5/coreorbis/tests/patchboot/test-patchboot.sh
#   PATCH_CPP=<another Patch.cpp> ps5/coreorbis/tests/patchboot/test-patchboot.sh     the same test on another version of the file
# Copyright (C) 2026 swordpdf
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
root=$(cd -- "$here/../../../.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/patchboot.XXXXXX")
trap 'rm -rf "$work"' EXIT
CXX=${CXX:-clang++-18}
flags=(-std=c++20 -O1 -g -mavx2 -D__PROSPERO__ -ffunction-sections -fdata-sections -I"$root" -I"$root/pcsx2"
  -I"$root/3rdparty/include" -I"$root/3rdparty/fmt/include" -I"$root/3rdparty/fast_float/include"
  -I"$root/3rdparty/simpleini/include" -I"$root/ps5/coreorbis/include-orbis")
pids=()
build() { "$CXX" "${flags[@]}" "${@:3}" -c "$1" -o "$work/$2.o" & pids+=($!); }
build "${PATCH_CPP:-$root/pcsx2/Patch.cpp}" patch -I"$root/pcsx2"
build "$here/patchboot_test.cpp" test
build "$root/common/MemoryInterface.cpp" meminterface
build "$root/common/SmallString.cpp" smallstring
build "$root/common/StringUtil.cpp" stringutil
build "$root/3rdparty/fmt/src/format.cc" fmt
for p in "${pids[@]}"; do wait "$p"; done
"$CXX" -Wl,--gc-sections "$work"/*.o -o "$work/patchboot_test"
"$work/patchboot_test" "$work/files"
