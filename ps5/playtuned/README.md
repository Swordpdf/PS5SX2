# PlayTuned builds

PlayTuned is PS5SX2's name for a build that the compiler optimises with counts from real play: which of the emulator's
functions and branches run, and how often. The compiler lays the hot code out together and makes its likely paths the fast
ones. (LLVM's documentation calls this profile-guided optimisation; our builds, notes and release texts say PlayTuned.)

## What is in this folder

| File | What it is |
|---|---|
| `ps5sx2.profdata.xz` | The counts a release build uses: LLVM 18's indexed format, packed with `xz -9e`. Makefile.vk unpacks it into the objects' folder; every object depends on it, so new counts compile everything again. |
| `build_profile_rt.sh` | Builds LLVM's profile runtime for the console. Only a counting build needs it. |
| `merge_profiles.sh` | Merges the console's raw counts files into one indexed file. |

## A release build

`PLAYTUNED=use` for both Makefile.vk and link-radv.sh. The objects go to `obj-vk-playtuned` and are compiled with
`-fprofile-instr-use`. `main-boot.cpp` is compiled by link-radv.sh with another clang and has no counts. Without `PLAYTUNED`
the build is the plain one (`obj-vk`), as before.

## New counts

1. **A counting build:** `PLAYTUNED=record` (objects in `obj-vk-playtuned-record`, compiled with `-fprofile-instr-generate`).
   link-radv.sh links LLVM's profile runtime from `PLAYTUNED_RT` (default `~/playtuned/rt`), which `build_profile_rt.sh` makes
   from compiler-rt's source of the SDK clang's release. Two changes are needed for the console, made in copies of LLVM's files:
   no binary IDs (a signed PS5 executable need not map its ELF header) and no `procctl` (the console stops the app for that call).
   A counting build runs about 40% slower; it is for counting, not for players.
2. **Play** the games on the console. The app writes `/data/PCSX2/logs/playtuned/ps5sx2-<time>-<pid>.profraw` every minute,
   after a bench run and when it leaves (`orbis-shims/OrbisPlayTuned.h`); each write replaces the last (totals since the start).
   Close PS5SX2 with the PS button: the last minute's write is kept.
3. **Merge.** The app's clang is 18, which reads indexed files up to its own version, so LLVM 21's `llvm-profdata` reads the raw
   files into LLVM's text form and LLVM 18's writes the indexed file (`merge_profiles.sh`). For a weighted merge give each file
   `--weighted-input=<weight>,<file>` to the first step. Then `xz -9e -c merged.profdata > ps5sx2.profdata.xz` here.

## The counts in this folder (2026-11-24/25, PS5 Pro)

13 games, 15 runs. Each game was first scaled to the same amount of emulated play time, then weighted by what players play:
half by how many consoles play it, a quarter by how often it runs below full speed, a quarter by where those slow moments spend
their time (from the session reports players send). The games' shares of the merged counts:

| Game | Share | Game | Share |
|---|---|---|---|
| Mortal Kombat: Shaolin Monks | 21.1% | Tekken Tag Tournament | 7.7% |
| God of War II | 13.5% | Scarface | 5.9% |
| God of War | 11.4% | Burnout 3 | 5.3% |
| Need for Speed: Most Wanted | 10.6% | Shadow of the Colossus | 4.3% |
| Black | 8.1% | Ratchet & Clank | 2.3% |
| Guitar Hero III | 7.9% | Ratchet & Clank 3, 2 | 1.1%, 0.9% |

## Measured (2026-11-25, PS5 Pro)

The same app built twice, with and without these counts, each game started as usual and its save state loaded three times
(60 seconds measured after each load, the speed target above what the console reaches, so the number is the console's own):

| Game | Without | PlayTuned | |
|---|---|---|---|
| Guitar Hero III | 292.2% | 322.4% | +10.3% |
| Shadow of the Colossus (EE at 300%) | 87.2% | 94.3% | +8.1% |
| Tekken Tag Tournament | 160.6% | 173.3% | +7.9% |
| Mortal Kombat: Shaolin Monks | 205.8% | 218.8% | +6.3% |
| The Punisher (not in the counts) | 181.8% | 193.5% | +6.4% |
| Black | 278.5% | 287.7% | +3.3% |
| Ratchet: Deadlocked (not in the counts) | 136.1% | 138.8% | +2.0% |
| The Lord of the Rings: The Return of the King (not in the counts; GPU-bound there) | 129.2% | 129.3% | +0.0% |
