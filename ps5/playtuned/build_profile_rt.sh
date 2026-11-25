#!/usr/bin/env bash
# LLVM's profile runtime (compiler-rt/lib/profile) for PS5SX2's PlayTuned counting build (README.md), compiled with the payload SDK's clang from LLVM's
# source of the same release (the raw profile format changes between releases; llvm-profdata of that release merges it), as
# libclang_rt.profile-x86_64_nosubmission.a: the name the PS5 target's instrumented objects ask the linker for.
set -euo pipefail
SDK=${SDK:-$HOME/ps5sx2-build/deps/sdk285}
# LLVM's compiler-rt/lib/profile and compiler-rt/include/profile of the SDK clang's release, with TAG.txt naming it
TOP=${LLVM_PROFILE_SRC:-$HOME/playtuned/llvm-profile-21.1.8}
SRC=$TOP/compiler-rt
P=$SRC/lib/profile
OUT=${PLAYTUNED_RT:-$HOME/playtuned/rt}  # link-radv.sh's PLAYTUNED_RT
[ "$(cat $TOP/TAG.txt)" = "llvmorg-21.1.8" ] || { echo "the source isn't llvmorg-21.1.8: stop"; exit 1; }
ver=$("$SDK/bin/prospero-clang" --version | sed -n 's/.*clang version \([0-9][0-9.]*\).*/\1/p' | head -1)
[ "$ver" = "21.1.8" ] || { echo "the SDK's clang is $ver, the source 21.1.8: stop"; exit 1; }
echo "== the target's macros: $("$SDK/bin/prospero-clang" -dM -E -x c /dev/null | grep -E '__PROSPERO__|__FreeBSD__ |__ELF__' | tr '\n' ' ')"
rm -rf "$OUT"; mkdir -p "$OUT/obj"
# No binary IDs: the platform file reads them from the ELF header in memory (__ehdr_start), which a signed PS5 executable need
# not map; its own fallback for a system without NT_GNU_BUILD_ID writes none. A copy is changed, LLVM's file is left as it is.
sed 's|^#ifdef NT_GNU_BUILD_ID$|#if defined(NT_GNU_BUILD_ID) \&\& !defined(__PROSPERO__) /* PS5SX2: no binary IDs on the PS5 */|' \
  "$P/InstrProfilingPlatformLinux.c" > "$OUT/obj/InstrProfilingPlatformLinux.c"
grep -q "PS5SX2: no binary IDs" "$OUT/obj/InstrProfilingPlatformLinux.c" || { echo "the platform file changed: stop"; exit 1; }
# No procctl (344g's crash, 2026-11-24): every write first asks FreeBSD's procctl whether a parent's exit would kill the process
# (PROC_PDEATHSIG_*), and the PS5 stops the app for that call (SYSTEM_ILLEGAL_FUNCTION_CALL). A PS5 app has no such parent, so
# its build takes the runtime's own branch for a system without it (nothing to suspend). Again a copy is changed.
sed 's|^#elif defined(__FreeBSD__)$|#elif defined(__FreeBSD__) \&\& !defined(__PROSPERO__) /* PS5SX2: the console stops the app for procctl */|' \
  "$P/InstrProfilingUtil.c" > "$OUT/obj/InstrProfilingUtil.c"
[ "$(grep -c "PS5SX2: the console stops the app for procctl" "$OUT/obj/InstrProfilingUtil.c")" = 2 ] ||
  { echo "the util file changed (expected 2 FreeBSD branches): stop"; exit 1; }
FLAGS=(-O2 -fno-profile-instr-generate -fno-profile-generate -ffunction-sections -fdata-sections -I"$SRC/include" -I"$P"
       -DCOMPILER_RT_HAS_ATOMICS=1 -DCOMPILER_RT_HAS_FCNTL_LCK=1 -Wno-unused-parameter)
objs=()
for f in InstrProfiling InstrProfilingBuffer InstrProfilingFile InstrProfilingInternal InstrProfilingMerge InstrProfilingMergeFile \
         InstrProfilingNameVar InstrProfilingValue InstrProfilingVersionVar InstrProfilingWriter; do
  "$SDK/bin/prospero-clang" "${FLAGS[@]}" -std=gnu11 -c "$P/$f.c" -o "$OUT/obj/$f.o"
  objs+=("$OUT/obj/$f.o")
done
for f in InstrProfilingPlatformLinux InstrProfilingUtil; do
  "$SDK/bin/prospero-clang" "${FLAGS[@]}" -std=gnu11 -c "$OUT/obj/$f.c" -o "$OUT/obj/$f.o"
  objs+=("$OUT/obj/$f.o")
done
if /usr/lib/llvm-21/bin/llvm-nm -u "$OUT/obj/InstrProfilingUtil.o" | grep -qw procctl; then echo "procctl still called: stop"; exit 1; fi
echo "== no procctl call left in InstrProfilingUtil.o"
"$SDK/bin/prospero-clang++" "${FLAGS[@]}" -std=c++17 -fno-exceptions -fno-rtti -c "$P/InstrProfilingRuntime.cpp" -o "$OUT/obj/InstrProfilingRuntime.o"
objs+=("$OUT/obj/InstrProfilingRuntime.o")
/usr/lib/llvm-21/bin/llvm-ar rcs "$OUT/libclang_rt.profile-x86_64_nosubmission.a" "${objs[@]}"
# Stand-ins for what the runtime needs and the console may not have, each in a member of its own (linked last, a member is taken
# only for a name nothing else defines): the host name (for a %h in the file name, which PS5SX2 doesn't use; the runtime's own
# lprofGetHostName is left out where there is no uname), the page size (the PS5's 16 KiB), and madvise and munmap as calls that
# change nothing (only the continuous and the page-release modes use them, which PS5SX2 doesn't).
mkdir -p "$OUT/standins"
cat > "$OUT/standins/hostname.c" <<'C'
#include <string.h>
int lprofGetHostName(char *Name, int Len) { if (Len <= 0) return -1; strncpy(Name, "ps5", (size_t)Len); Name[Len - 1] = 0; return 0; }
C
cat > "$OUT/standins/getpagesize.c" <<'C'
int getpagesize(void) { return 16384; }
C
cat > "$OUT/standins/madvise.c" <<'C'
#include <errno.h>
#include <stddef.h>
int madvise(void *addr, size_t len, int advice) { (void)addr; (void)len; (void)advice; errno = ENOSYS; return -1; }
C
cat > "$OUT/standins/munmap.c" <<'C'
#include <errno.h>
#include <stddef.h>
int munmap(void *addr, size_t len) { (void)addr; (void)len; errno = ENOSYS; return -1; }
C
sobjs=()
for f in hostname getpagesize madvise munmap; do
  "$SDK/bin/prospero-clang" -O2 -fno-profile-instr-generate -c "$OUT/standins/$f.c" -o "$OUT/standins/$f.o"
  sobjs+=("$OUT/standins/$f.o")
done
/usr/lib/llvm-21/bin/llvm-ar rcs "$OUT/libplaytuned_ps5_standins.a" "${sobjs[@]}"
echo "== stand-ins: $(ls $OUT/standins/*.o | wc -l) members in libplaytuned_ps5_standins.a"
echo "== built: $(ls -la $OUT/libclang_rt.profile-x86_64_nosubmission.a | awk '{print $5}') bytes, ${#objs[@]} objects"
echo "== what it needs from outside itself:"
/usr/lib/llvm-21/bin/llvm-nm -u --format=just-symbols "$OUT/libclang_rt.profile-x86_64_nosubmission.a" | sort -u > /tmp/rt.undef
/usr/lib/llvm-21/bin/llvm-nm --defined-only --format=just-symbols "$OUT/libclang_rt.profile-x86_64_nosubmission.a" | sort -u > /tmp/rt.def
comm -23 /tmp/rt.undef /tmp/rt.def | grep -v "^__llvm_profile_\|^__start___llvm\|^__stop___llvm\|^__llvm_prf" | tr '\n' ' '; echo
