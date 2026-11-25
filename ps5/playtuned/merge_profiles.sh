#!/usr/bin/env bash
# The PlayTuned recording build's counts from the console (logs/playtuned/*.profraw, one file per run of the app with its
# totals) into one indexed file (default ~/playtuned/ps5sx2.profdata); `xz -9e` it into ps5/playtuned/ps5sx2.profdata.xz for
# a PLAYTUNED=use build (Makefile.vk). For a weighted merge see README.md. The app is compiled by
# clang 18 (the build puts ~/lldbin first in PATH; the SDK wrapper runs the clang++ it finds), whose reader takes indexed files up
# to its own version: LLVM 21's llvm-profdata reads the raw files (written by the console runtime, LLVM 21's source) into LLVM's
# text form, and LLVM 18's writes the indexed file from that.
#   merge_profiles.sh <folder with the .profraw files> [out.profdata]
set -euo pipefail
IN=${1:?usage: merge_profiles.sh <folder with the .profraw files>}
OUT=${2:-$HOME/playtuned/ps5sx2.profdata}
PD21=/usr/lib/llvm-21/bin/llvm-profdata
PD18=/usr/lib/llvm-18/bin/llvm-profdata
mapfile -t files < <(find "$IN" -maxdepth 1 -name '*.profraw' -size +0 | sort)
[ ${#files[@]} -gt 0 ] || { echo "no .profraw files in $IN"; exit 1; }
for f in "${files[@]}"; do
  printf '%-40s %8d KB  ' "$(basename "$f")" $(( $(stat -c %s "$f") / 1024 ))
  "$PD21" show "$f" 2>&1 | grep -E "^(Total functions|Total count)" | tr '\n' ' '; echo
done
"$PD21" merge --failure-mode=warn --text -o "$OUT.proftext" "${files[@]}"
"$PD18" merge -o "$OUT.new" "$OUT.proftext"
mv "$OUT.new" "$OUT"
echo "== merged ${#files[@]} runs into $OUT ($(( $(stat -c %s "$OUT") / 1024 )) KB; text $(( $(stat -c %s "$OUT.proftext") / 1024 )) KB)"
printf '== indexed format version %d (written by LLVM 18)\n' "0x$(od -A n -t x8 -j 8 -N 8 "$OUT" | tr -d ' ')"
"$PD18" show "$OUT" 2>&1 | grep -E "^(Total functions|Maximum function count|Total count)"
