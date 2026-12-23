#!/usr/bin/env bash
# PS5SX2 (2.63, AI-assisted): the payload SDK PS5SX2's payload ELFs are built with (the disc helper, the notification, keyboard, texture and
# relaunch payloads inside the eboot, the installer). A payload carries the SDK's start-up code, and that code quits on a firmware it has no
# kernel offsets for: v0.42's knew firmware up to 13.60, so on 14.00 and later none of them ran.
#
#   ps5/payload-sdk/build-payload-sdk.sh <new folder> [<ps5-payload-dev/sdk clone> [<ps5-payload-sdk.zip of v0.50>]]
#
# = the ps5-payload-dev SDK's v0.50 release, with crt1.o built from its main branch at REV (firmware 14.23, 14.40 and 14.42, two buffer overflow
# fixes; everything that changed since v0.50 is in crt/) and crt-iommu-on-demand.patch: the start-up code searches kernel memory for the IOMMU's
# data only when a payload uses it (none of PS5SX2's does), not at every start. Without the two paths, both are fetched from GitHub.
# The app's own code is still compiled with deps/sdk285 (it has no kernel code of the SDK's).
#
# Copyright (C) 2026 swordpdf
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
REV=dfcd88c5b30c6afd60a8ee771e46fef23e6a6aa0
ZIP_SHA=2993a69e52fea04a32bf1753318fc60b3f918ab635bdf946870e7d1849557bb2
URL=https://github.com/ps5-payload-dev/sdk
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
out=${1:?usage: build-payload-sdk.sh <new folder> [<sdk clone> [<v0.50 zip>]]}
[[ ! -e $out ]] || { echo "error: $out is there already" >&2; exit 1; }
LLVM=${LLVM_BIN:-/usr/lib/llvm-18/bin}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
clone=${2:-$work/clone}
[[ -d $clone/.git ]] || git clone -q "$URL.git" "$clone"
zip=${3:-$work/sdk.zip}
[[ -f $zip ]] || curl -fsSL -o "$zip" "$URL/releases/download/v0.50/ps5-payload-sdk.zip"
[[ $(sha256sum < "$zip" | cut -c1-64) == "$ZIP_SHA" ]] || { echo "error: $zip is not the v0.50 release" >&2; exit 1; }

mkdir "$work/src" "$work/rel"
git -C "$clone" archive "$REV" | tar -x -C "$work/src"
patch -s -p1 -d "$work/src" < "$here/crt-iommu-on-demand.patch"
make -s -C "$work/src/crt" crt1.o CC="$LLVM/clang" LD="$LLVM/ld.lld" AR="$LLVM/llvm-ar"
python3 -I -c 'import sys, zipfile; zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])' "$zip" "$work/rel"
root=$work/rel/ps5-payload-sdk
chmod +x "$root"/bin/*
install -m 644 "$work/src/crt/crt1.o" "$root/target/lib/crt1.o"
printf 'ps5-payload-dev/sdk v0.50 + crt1.o from %s + crt-iommu-on-demand.patch (sha256 %s)\n' "$REV" \
  "$(sha256sum < "$here/crt-iommu-on-demand.patch" | cut -c1-16)" > "$root/PS5SX2-SDK.txt"
# the newest firmwares the start-up code knows, from the source the crt was built from (check-firmware.sh reads this file)
grep -oE 'case 0x[0-9]{7,8}:' "$work/src/crt/kernel.c" | grep -oE '0x[0-9]+' | sort -u > "$root/PS5SX2-firmwares.txt"
mkdir -p "$(dirname -- "$out")"
mv "$root" "$out"
echo "$out: $(cat "$out/PS5SX2-SDK.txt")"
echo "firmwares: $(wc -l < "$out/PS5SX2-firmwares.txt"), the newest $(sort "$out/PS5SX2-firmwares.txt" | awk 'length($0) == 10' | tail -1)"
