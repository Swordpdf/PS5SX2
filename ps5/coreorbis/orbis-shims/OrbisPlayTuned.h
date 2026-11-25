// PS5SX2 (2026-11-24, AI-assisted; named by the owner): PlayTuned builds, compiled from the counts of real
// play sessions (the compiler's profile-guided optimisation). A recording build (Makefile.vk PLAYTUNED=record) counts what the
// emulator's code does on the console, and these write the counts; a PLAYTUNED=use build is compiled with them. LLVM's profile
// runtime writes only at exit, which a PS5 app never reaches (it leaves through the system), so the app writes itself: every
// minute, at the end of a bench run and as it leaves. Each write replaces the last (the counts are totals since the start),
// through a temporary file, so a crash in the middle of one leaves the one before. All are empty calls in any other build.
//
// Copyright (C) 2026 swordpdf
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Names this run's file, logs/playtuned/ps5sx2-<start time>-<pid>.profraw (once; a later call does nothing).
void OrbisPlayTunedStart();

// The counts so far into this run's file, in place of the last write; `why` is for the log line.
void OrbisPlayTunedWrite(const char* why);

// True in a recording build.
bool OrbisPlayTunedRecording();
