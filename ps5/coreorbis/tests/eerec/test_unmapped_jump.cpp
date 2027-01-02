// PS5SX2 2.64 (AI-assisted): PC test of an EE jump to an address with no memory behind it. The dispatchers (_DynGen_JITCompile,
// _DynGen_DispatcherReg, _DynGen_UnmappedRecLUTPage) and recRecompile's check (the 264-NOMEM marks) are taken from iR5900.cpp by
// test-eerec.sh, the links from pcsx2/x86/BaseblockEx.cpp, and run with the real emitter.
// A jump through a register finds the address in recLUT and ends in recError. A direct one (J, JAL, a branch, a block that runs on)
// is linked to JITCompile and never looks at recLUT: recRecompile read the first opcode through a null pointer and the app closed
// (signal 11 at address 0, the most common crash of 2.62). The addresses are from those logs. Without the check (a child process)
// the same jump still ends in that signal, so the test would notice if it stopped reproducing the crash.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "common/emitter/x86emitter.h"
#include "pcsx2/x86/BaseblockEx.h"

#include <csetjmp>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace x86Emitter;

extern int g_assert_failures; // stubs.cpp

static constexpr u32 RAM_SIZE = 32u << 20;

// recLUT, the PC and the code in one block below 2 GiB, in reach of the emitter's 32-bit displacements (the program is too: -no-pie).
struct Regs { u32 pc; };
struct Shared
{
	uptr lut[0x10000];
	Regs regs;
	u8 code[1 << 20];
};
static Shared* s_shared;
static BASEBLOCK* s_ram_blocks;
static BASEBLOCK* s_unmapped_blocks;
static u32* s_ram;
#define recLUT (s_shared->lut)
#define cpuRegs (s_shared->regs)

static BaseBlocks recBlocks;
static const void* DispatcherReg = nullptr;
static const void* JITCompile = nullptr;
static const void* UnmappedRecLUTPage = nullptr;

// vtlb_GetPhyPtr's answer: null where the PS2 has no memory.
static void* PSM(u32 mem)
{
	mem &= 0x1fffffff;
	return mem < RAM_SIZE ? reinterpret_cast<u8*>(s_ram) + mem : nullptr;
}

enum { RAN = 1, ERROR = 2 };
static std::jmp_buf s_exit;
static u32 s_error_pc;
static bool s_check = true;
static int s_compiles;
static u8* s_block_ptr;

static void BlockRuns() { std::longjmp(s_exit, RAN); }
static void recError(u32 error)
{
	s_error_pc = cpuRegs.pc;
	std::longjmp(s_exit, error == 0 ? ERROR : 99);
}

static void recRecompile(const u32 startpc)
{
	s_compiles++;
	if (s_check)
	{
#include "nomem_check.inc" // extracted from iR5900.cpp
	}
	const u32 code = *reinterpret_cast<volatile u32*>(PSM(startpc)); // as recRecompile's first read: cpuRegs.code = *(int*)PSM(i)
	(void)code;
	xSetPtr(s_block_ptr);
	u8* const fn = xGetAlignedCallTarget();
	xFastCall(reinterpret_cast<const void*>(BlockRuns));
	s_block_ptr = xGetPtr();
	recBlocks.New(startpc, reinterpret_cast<uptr>(fn));
	reinterpret_cast<BASEBLOCK*>(recLUT[startpc >> 16] + static_cast<uptr>(startpc) * 2)->SetFnptr(reinterpret_cast<uptr>(fn));
}

#include "dispatchers.inc" // extracted from iR5900.cpp

static void Setup()
{
	s_shared = static_cast<Shared*>(mmap(nullptr, sizeof(Shared), PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_32BIT, -1, 0));
	if (s_shared == MAP_FAILED)
		std::exit(2);
	s_ram = static_cast<u32*>(std::calloc(1, RAM_SIZE));
	s_ram_blocks = static_cast<BASEBLOCK*>(std::calloc(RAM_SIZE / 4, sizeof(BASEBLOCK)));
	s_unmapped_blocks = static_cast<BASEBLOCK*>(std::calloc(0x10000 / 4, sizeof(BASEBLOCK)));
	xSetTextPtr(nullptr);
	xSetPtr(s_shared->code);
	DispatcherReg = _DynGen_DispatcherReg();
	JITCompile = _DynGen_JITCompile();
	UnmappedRecLUTPage = _DynGen_UnmappedRecLUTPage();
	recBlocks.SetJITCompile(JITCompile);
	s_block_ptr = xGetPtr();
	for (u32 i = 0; i < RAM_SIZE / 4; i++)
		s_ram_blocks[i].SetFnptr(reinterpret_cast<uptr>(JITCompile));
	for (u32 i = 0; i < 0x10000 / 4; i++)
		s_unmapped_blocks[i].SetFnptr(reinterpret_cast<uptr>(UnmappedRecLUTPage));
	for (u32 page = 0; page < 0x10000; page++) // recLUT_SetPage
	{
		BASEBLOCK* const base = page < (RAM_SIZE >> 16) ? s_ram_blocks + (page << 14) : s_unmapped_blocks;
		recLUT[page] = reinterpret_cast<uptr>(base) - (static_cast<uptr>(page) << 17);
	}
}

// What a block of the game does at its end: the new PC stored, then a direct jump (recBlocks.Link) or one through the dispatcher.
static int Jump(u32 pc, bool direct)
{
	xSetPtr(s_block_ptr);
	u8* const fn = xGetAlignedCallTarget();
	xMOV(ptr32[&cpuRegs.pc], pc);
	if (direct)
		recBlocks.Link(pc, xJcc32());
	else
		xJMP(DispatcherReg);
	s_block_ptr = xGetPtr();
	s_error_pc = 0;
	const int how = setjmp(s_exit);
	if (how == 0)
	{
		// The recompiler enters with the stack as at a function's first instruction (recExecute's call, then 8 bytes).
		asm volatile("andq $-16, %%rsp\n\tjmp *%0" : : "r"(fn) : "memory");
		__builtin_unreachable();
	}
	return how;
}

static int g_fails = 0;
static void Expect(bool ok, const char* what, u32 pc)
{
	std::printf("%s  %s (%08x)\n", ok ? "PASS" : "FAIL", what, pc);
	if (!ok)
		g_fails++;
}

static void OnSegv(int, siginfo_t* info, void*) { _exit(info->si_addr == nullptr ? 42 : 43); }

// The jump without the check, in a child: 42 = signal 11 at address 0.
static int ChildWithoutCheck(u32 pc)
{
	std::fflush(stdout);
	const pid_t child = fork();
	if (child == 0)
	{
		struct sigaction sa = {};
		sa.sa_sigaction = OnSegv;
		sa.sa_flags = SA_SIGINFO;
		sigaction(SIGSEGV, &sa, nullptr);
		s_check = false;
		_exit(Jump(pc, true));
	}
	int status = 0;
	waitpid(child, &status, 0);
	return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

int main()
{
	Setup();
	Expect(Jump(0x00100008, true) == RAN && s_compiles == 1, "a direct jump into RAM compiles the block and runs it", 0x00100008);
	Expect(Jump(0x00100008, true) == RAN && s_compiles == 1, "the second time it runs the compiled block", 0x00100008);
	Expect(Jump(0x00200000, false) == RAN, "a register jump into RAM runs", 0x00200000);
	Expect(Jump(RAM_SIZE - 4, true) == RAN, "the last word of RAM still runs", RAM_SIZE - 4);

	// From the logs: the first address after RAM, and where mods, a damaged BIOS and damaged games jumped.
	for (const u32 pc : {0x02000000u, 0x020b0400u, 0x04f928b4u, 0x0588c090u, 0x05a983fcu, 0x05fc00d8u, 0x0aff1224u, 0x0c018100u})
	{
		Expect(Jump(pc, false) == ERROR && s_error_pc == pc, "a register jump to no memory ends in recError", pc);
		Expect(ChildWithoutCheck(pc) == 42, "a direct one without the check: signal 11 at address 0, as in the logs", pc);
		Expect(Jump(pc, true) == ERROR && s_error_pc == pc, "a direct one with the check ends in recError too", pc);
	}
	Expect(Jump(0x00100008, true) == RAN, "RAM still runs afterwards", 0x00100008);
	Expect(g_assert_failures == 0, "no assertion in the emitter", 0);
	std::printf("failed %d\n", g_fails);
	if (g_fails)
		return 1;
	std::printf("ALL PASSED\n");
	return 0;
}
