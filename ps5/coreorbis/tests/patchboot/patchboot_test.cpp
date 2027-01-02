// PS5SX2 2.64 (AI-assisted), PC test: no patch or cheat is written into the PS2's memory before the game's own ELF runs.
// The real pcsx2/Patch.cpp, built with the PS5 branch (fe_pnach.h's file rule), against files in a temporary folder and a fake
// EE memory. The calls are the ones VMManager.cpp makes, in its order: UpdateDiscDetails (CRC 0), a vsync while the BIOS runs,
// HandleELFChange with the ELF's CRC, ELFLoadingOnCPUThread (CRC 0 again) for a game's next ELF.
// 2.50 to 2.63 matched the files by serial alone at CRC 0: a full boot with a patch on overwrote the BIOS's code each frame and the
// app closed seconds after the start (signal 11 at address 0). The addresses below are the ones in those logs.
//   ps5/coreorbis/tests/patchboot/test-patchboot.sh
// Copyright (C) 2026 swordpdf
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Achievements.h"
#include "Config.h"
#include "GameDatabase.h"
#include "Host.h"
#include "IopMem.h"
#include "Memory.h"
#include "Patch.h"
#include "R5900.h"
#include "VMManager.h"

#include "common/Console.h"
#include "common/FileSystem.h"
#include "common/Path.h"

#include <zip.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>

// ---- what Patch.cpp needs from the rest of PCSX2 ----
static std::map<u32, u8> s_ee; // physical address -> byte; 0x20000000 (uncached) is the same memory
static int s_writes = 0;
static std::vector<std::string> s_enabled_patches, s_enabled_cheats;

static u32 Phys(u32 a) { return a & 0x1fffffff; }
static u64 Get(u32 a, int n)
{
	u64 v = 0;
	for (int i = 0; i < n; i++)
		v |= static_cast<u64>(s_ee[Phys(a) + i]) << (8 * i);
	return v;
}
static bool Put(u32 a, u64 v, int n)
{
	s_writes++;
	for (int i = 0; i < n; i++)
		s_ee[Phys(a) + i] = static_cast<u8>(v >> (8 * i));
	return true;
}

#define FAKE_MEMORY(cls) \
	u8 cls::Read8(u32 a, bool* v) { if (v) *v = true; return static_cast<u8>(Get(a, 1)); } \
	u16 cls::Read16(u32 a, bool* v) { if (v) *v = true; return static_cast<u16>(Get(a, 2)); } \
	u32 cls::Read32(u32 a, bool* v) { if (v) *v = true; return static_cast<u32>(Get(a, 4)); } \
	u64 cls::Read64(u32 a, bool* v) { if (v) *v = true; return Get(a, 8); } \
	u128 cls::Read128(u32 a, bool* v) { if (v) *v = true; return u128::From64(Get(a, 8)); } \
	bool cls::ReadBytes(u32, void*, u32) { return false; } \
	bool cls::Write8(u32 a, u8 v) { return Put(a, v, 1); } \
	bool cls::Write16(u32 a, u16 v) { return Put(a, v, 2); } \
	bool cls::Write32(u32 a, u32 v) { return Put(a, v, 4); } \
	bool cls::Write64(u32 a, u64 v) { return Put(a, v, 8); } \
	bool cls::Write128(u32, u128) { return false; } \
	bool cls::WriteBytes(u32, const void*, u32) { return false; } \
	bool cls::CompareBytes(u32, const void*, u32) { return false; }
FAKE_MEMORY(EEMemoryInterface)
FAKE_MEMORY(IOPMemoryInterface)

// EmuConfig as zeroed memory, without Pcsx2Config's constructors (Pcsx2Config.cpp); main() sets the few settings Patch.cpp reads.
alignas(64) static unsigned char s_config[sizeof(Pcsx2Config)] __asm__("EmuConfig") __attribute__((used));
__asm__(".globl EmuConfig");
R5900cpu* Cpu = nullptr;
namespace EmuFolders
{
	std::string Cache, Cheats, Patches, Resources;
}
const char* Pcsx2Config::GSOptions::AspectRatioNames[] = {"Stretch", "Auto 4:3/3:2", "4:3", "16:9", "10:7", nullptr};
bool Achievements::IsHardcoreModeActive() { return false; }
std::string VMManager::GetDiscPath() { return "/data/PCSX2/games/a game.iso"; }
const std::string* GameDatabaseSchema::GameEntry::findPatch(u32) const { return nullptr; }
const GameDatabaseSchema::GameEntry* GameDatabase::findGame(const std::string_view) { return nullptr; }
int Host::GetIntSettingValue(const char*, const char*, int d) { return d; }
std::string Host::GetStringSettingValue(const char*, const char*, const char* d) { return d; }
std::vector<std::string> Host::GetStringListSetting(const char* section, const char* key)
{
	if (std::strcmp(key, "Enable") != 0)
		return {};
	return std::strcmp(section, "Patches") == 0 ? s_enabled_patches : s_enabled_cheats;
}
std::string Host::TranslatePluralToString(const char*, const char* msg, const char*, int) { return msg; }
const char* Host::TranslateToCString(const std::string_view, const std::string_view msg) { return msg.data(); }
std::string_view Host::TranslateToStringView(const std::string_view, const std::string_view msg) { return msg; }
std::string Host::TranslateToString(const std::string_view, const std::string_view msg) { return std::string(msg); }
void Host::AddIconOSDMessage(std::string, const char*, const std::string_view, float) {}
std::optional<std::string> FileSystem::ReadFileToString(const char* path)
{
	std::FILE* f = std::fopen(path, "rb");
	if (!f)
		return std::nullopt;
	std::string out(65536, '\0');
	out.resize(std::fread(out.data(), 1, out.size(), f));
	std::fclose(f);
	return out;
}
LOGLEVEL Log::GetMaxLevel() { return LOGLEVEL_INFO; }
void Log::Write(LOGLEVEL, ConsoleColors, const std::string_view) {}
void Log::Writev(LOGLEVEL, ConsoleColors, const char*, va_list) {}
void Log::WriteFmtArgs(LOGLEVEL, ConsoleColors, fmt::string_view, fmt::format_args) {}
void Host::RunOnCPUThread(std::function<void()> f, bool) { f(); }
std::string Path::Combine(const std::string_view a, const std::string_view b) { return std::string(a) + "/" + std::string(b); }
std::string_view Path::GetFileTitle(const std::string_view path)
{
	const std::string_view name = path.substr(path.rfind('/') + 1);
	return name.substr(0, name.rfind('.'));
}
void pxOnAssertFail(const char* file, int line, const char*, const char* msg)
{
	std::fprintf(stderr, "assertion: %s:%d: %s\n", file, line, msg);
	std::abort();
}
void* vtlb_GetPhyPtr(u32) { return nullptr; }
template <typename T> void vtlb_memWrite(u32, T) {}
template void vtlb_memWrite<u32>(u32, u32);
// no patches.zip, as on the console
zip_source_t* zip_source_file_create(const char*, uint64_t, int64_t, zip_error_t*) { return nullptr; }
zip_t* zip_open_from_source(zip_source_t*, int, zip_error_t*) { return nullptr; }
const char* zip_error_strerror(zip_error_t*) { return "no zip"; }
void zip_source_free(zip_source_t*) {}
int zip_close(zip_t*) { return 0; }
zip_file_t* zip_fopen_index(zip_t*, uint64_t, zip_flags_t) { return nullptr; }
int zip_fclose(zip_file_t*) { return 0; }
int64_t zip_fread(zip_file_t*, void*, uint64_t) { return -1; }
int64_t zip_name_locate(zip_t*, const char*, zip_flags_t) { return -1; }
int zip_stat_index(zip_t*, uint64_t, zip_flags_t, zip_stat_t*) { return -1; }

// ---- the test ----
static int g_fails = 0, g_checks = 0;
static void Check(bool ok, const std::string& what)
{
	g_checks++;
	if (!ok)
		g_fails++;
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
}

static void WriteFile(const std::string& path, const std::string& text)
{
	std::filesystem::create_directories(std::filesystem::path(path).parent_path());
	if (std::FILE* f = std::fopen(path.c_str(), "wb"))
	{
		std::fwrite(text.data(), 1, text.size(), f);
		std::fclose(f);
	}
}

static constexpr u32 CODE = 0x27bdffe0; // what stands in memory before a patch: an instruction of the BIOS or of an ELF

struct Game
{
	std::string serial;
	u32 crc;
	u32 addr;    // the patch's address
	bool loads;  // the file belongs to this version, so its patch must run in the game
};

// A few frames; true when something was written at the patch's address, or anywhere.
static bool FramesWrite(const Game& g)
{
	for (int i = 0; i < 4; i++)
		s_ee[Phys(g.addr) + i] = static_cast<u8>(CODE >> (8 * i));
	s_writes = 0;
	for (int i = 0; i < 3; i++)
		Patch::ApplyVsyncPatches();
	return s_writes != 0 || Get(g.addr, 4) != CODE;
}

static void Session(const std::string& name, const Game& g)
{
	s_ee.clear();
	Patch::UnloadPatches();

	Patch::ReloadPatches(g.serial, 0, true, true, false, false); // VMManager::UpdateDiscDetails at a game start
	Check(Patch::GetAllActivePatchesCount() == 0, name + ": nothing active while the BIOS starts");
	Check(!FramesWrite(g), name + ": the BIOS's memory is left alone");

	Patch::ReloadPatches(g.serial, g.crc, false, false, false, true); // HandleELFChange: the ELF runs
	Patch::ApplyBootPatches();
	Check((Patch::GetAllActivePatchesCount() != 0) == g.loads, name + (g.loads ? ": active in the game" : ": not active in the game (another version's file)"));
	Check(FramesWrite(g) == g.loads, name + (g.loads ? ": written in the game" : ": never written"));

	Patch::ReloadPatches(g.serial, 0, false, false, false, true); // ELFLoadingOnCPUThread: the game loads its next ELF
	Check(!FramesWrite(g), name + ": the next ELF is left alone while it loads");

	Patch::ReloadPatches(g.serial, g.crc, false, false, false, true); // and runs
	Check(FramesWrite(g) == g.loads, name + ": as before once it runs");
}

int main(int argc, char** argv)
{
	if (argc < 2)
		return 2;
	const std::string root = argv[1];
	EmuFolders::Patches = root + "/patches";
	EmuFolders::Cheats = root + "/cheats";
	EmuFolders::Cache = root + "/cache";
	EmuFolders::Resources = root + "/resources";
	std::filesystem::create_directories(EmuFolders::Cache);
	EmuConfig.EnablePatches = true;
	EmuConfig.EnableWideScreenPatches = true;
	s_enabled_patches = {"No-Interlacing"};

	// The reports' case: PCSX2's own file name, the disc's own version, the address of GTA III's patch.
	WriteFile(EmuFolders::Patches + "/SLUS-20062_5E115FB6.pnach", "[No-Interlacing]\npatch=1,EE,2011299C,word,00000000\n");
	Session("<serial>_<crc>.pnach", {"SLUS-20062", 0x5E115FB6, 0x2011299C, true});

	// Kingdom Hearts Final Mix (English): the file is for another version, which only the CRC tells.
	WriteFile(EmuFolders::Patches + "/SLPS-25198_3E68955A.pnach", "[Widescreen 16:9]\npatch=1,EE,204951D0,word,3F400000\n");
	Session("another version's file", {"SLPS-25198", 0x6993DF93, 0x204951D0, false});

	// 2.41's wider names keep working in the game: the serial alone, a folder named after it, place 2, an extended code.
	WriteFile(EmuFolders::Patches + "/SLUS-20811.pnach", "[Widescreen 16:9]\npatch=2,EE,2011060C,extended,3C013F40\n");
	Session("<serial>.pnach", {"SLUS-20811", 0xCB99CD12, 0x2011060C, true});
	WriteFile(EmuFolders::Patches + "/SLUS-21331/my patches.pnach", "[Widescreen 16:9]\npatch=1,EE,2044E6D8,word,3F400000\n");
	Session("a folder named after the serial", {"SLUS-21331", 0xB44896B7, 0x2044E6D8, true});

	// Cheats: a file without [names] (on by itself), then a named one with cheats on.
	WriteFile(EmuFolders::Cheats + "/SLUS-21376_5C891FF1.pnach", "patch=1,EE,203BE83C,extended,00000001\n");
	Session("a cheat without a name", {"SLUS-21376", 0x5C891FF1, 0x203BE83C, true});
	EmuConfig.EnableCheats = true;
	s_enabled_cheats = {"Money"};
	WriteFile(EmuFolders::Cheats + "/SLUS-21590_4F32A11F.pnach", "[Money]\npatch=1,EE,21FB5830,extended,00000001\n");
	Session("a named cheat", {"SLUS-21590", 0x4F32A11F, 0x21FB5830, true});

	// A list for a menu (all versions) still works before the game ran once.
	Check(!Patch::GetPatchInfo("SLUS-20062", 0, false, true, nullptr).empty(), "the patch list without a CRC still names the file's patches");

	std::printf("%d checks, %d failed\n%s\n", g_checks, g_fails, g_fails ? "PATCHBOOT TESTS FAILED" : "PATCHBOOT TESTS PASSED");
	return g_fails ? 1 : 0;
}
