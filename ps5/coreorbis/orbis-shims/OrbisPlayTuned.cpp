// PS5SX2 (2026-11-24, AI-assisted): a PlayTuned recording build's writes of its counts (OrbisPlayTuned.h).
//
// Copyright (C) 2026 swordpdf
// SPDX-License-Identifier: GPL-3.0-or-later
#include "OrbisPlayTuned.h"

#ifdef PS5SX2_PLAYTUNED_RECORD

#include "OrbisPaths.h"

#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <mutex>
#include <string>

// LLVM's profile runtime (linked into a recording build only; link-radv.sh)
extern "C" int __llvm_profile_write_file(void);
extern "C" void __llvm_profile_set_filename(const char* name);

namespace
{
	std::mutex s_lock;
	std::string s_tmp, s_final;
	bool s_started = false;
	unsigned s_writes = 0;

	constexpr const char* kEarlyFile = "/data/PCSX2/logs/playtuned/start.profraw.tmp";

	// Before the runtime's own start: its static constructor (default priority) reads LLVM_PROFILE_FILE and makes that file, so the
	// file is in the logs folder from the first moment, not wherever the app's working folder is.
	__attribute__((constructor(101))) void PlayTunedBeforeTheRuntime()
	{
		mkdir("/data/PCSX2/logs", 0777);
		mkdir("/data/PCSX2/logs/playtuned", 0777);
		setenv("LLVM_PROFILE_FILE", kEarlyFile, 1);
	}
} // namespace

bool OrbisPlayTunedRecording()
{
	return true;
}

void OrbisPlayTunedStart()
{
	std::lock_guard<std::mutex> lock(s_lock);
	if (s_started)
		return;
	s_started = true;
	mkdir(OrbisLogPath("playtuned").c_str(), 0777);
	char name[96];
	std::snprintf(name, sizeof(name), "playtuned/ps5sx2-%lld-%d", static_cast<long long>(time(nullptr)), static_cast<int>(getpid()));
	s_final = OrbisLogPath(name) + ".profraw";
	s_tmp = s_final + ".tmp";
	__llvm_profile_set_filename(s_tmp.c_str());
	unlink(kEarlyFile);
	std::printf("[playtuned] recording build: this run's counts go to %s (written every minute, after a bench run and on leaving)\n",
		s_final.c_str());
	std::fflush(stdout);
}

void OrbisPlayTunedWrite(const char* why)
{
	std::lock_guard<std::mutex> lock(s_lock);
	if (!s_started)
		return;
	unlink(s_tmp.c_str()); // the runtime appends: each write starts a new file
	const int rc = __llvm_profile_write_file();
	struct stat st{};
	const bool ok = rc == 0 && stat(s_tmp.c_str(), &st) == 0 && st.st_size > 0 && rename(s_tmp.c_str(), s_final.c_str()) == 0;
	s_writes++;
	// every write said for the first three, then the failures and every tenth (the minute's writes would fill the log)
	if (!ok || s_writes <= 3 || s_writes % 10 == 0)
	{
		std::printf("[playtuned] %s: %s (write %u, %lld bytes, rc %d)\n", why ? why : "?", ok ? "counts written" : "the write FAILED",
			s_writes, static_cast<long long>(st.st_size), rc);
		std::fflush(stdout);
	}
}

#else

bool OrbisPlayTunedRecording()
{
	return false;
}

void OrbisPlayTunedStart()
{
}

void OrbisPlayTunedWrite(const char*)
{
}

#endif
