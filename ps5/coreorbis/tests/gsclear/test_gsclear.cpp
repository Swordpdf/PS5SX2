// PS5 port host test (2026-11-25, AI-assisted): GSClearRect::Clear (GS/Renderers/HW/GSClearRect.h) leaves the 4 MB of GS
// memory exactly as the per-pixel loops it replaces (GSRendererHW::ClearGSLocalMemory before) for random buffers, rects,
// values and masks, in every format ClearGSLocalMemory clears (32-, 24- and 16-bit, colour and depth, both 16-bit swizzles).
//
// Copyright (C) 2026 swordpdf
// SPDX-License-Identifier: GPL-3.0-or-later
#include "GS/GSLocalMemory.h"
#include "GS/Renderers/HW/GSClearRect.h"

#include <sys/mman.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>

// GS memory as GSLocalMemory has it (GSAllocateWrappedMemory(4 MB, 4)): the same 4 MB mapped four times in a row, so a
// pixel address past the end lands back at the start, which the per-pixel addresses rely on.
static u8* WrappedGSMemory()
{
	const size_t size = 4u << 20;
	const int fd = memfd_create("gsmem", 0);
	if (fd < 0 || ftruncate(fd, static_cast<off_t>(size)) != 0)
		std::abort();
	u8* base = static_cast<u8*>(mmap(nullptr, size * 4, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
	if (base == MAP_FAILED)
		std::abort();
	for (int i = 0; i < 4; i++)
		if (mmap(base + size * i, size, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, fd, 0) == MAP_FAILED)
			std::abort();
	close(fd);
	return base;
}

// The loops of GSRendererHW::ClearGSLocalMemory before (one pixel at a time), as the reference.
template <typename T>
static void Reference(T* vm, const GSOffset& off, int left, int top, int right, int bottom, T value, T keep)
{
	for (int y = top; y < bottom; y++)
	{
		GSOffset::PAHelper pa = off.paMulti(0, y);
		for (int x = left; x < right; x++)
			vm[pa.value(x)] = static_cast<T>(value | (vm[pa.value(x)] & keep));
	}
}

struct Fmt
{
	u32 psm;
	const GSSwizzleInfo* swz;
	const char* name;
	int bits; // 32, 24 or 16
};

int main()
{
	const Fmt fmts[] = {
		{PSMCT32, &GSLocalMemory::swizzle32, "CT32", 32}, {PSMCT24, &GSLocalMemory::swizzle32, "CT24", 24},
		{PSMZ32, &GSLocalMemory::swizzle32Z, "Z32", 32}, {PSMZ24, &GSLocalMemory::swizzle32Z, "Z24", 24},
		{PSMCT16, &GSLocalMemory::swizzle16, "CT16", 16}, {PSMCT16S, &GSLocalMemory::swizzle16S, "CT16S", 16},
		{PSMZ16, &GSLocalMemory::swizzle16Z, "Z16", 16}, {PSMZ16S, &GSLocalMemory::swizzle16SZ, "Z16S", 16},
	};
	const size_t SIZE = 4u << 20;
	u8* const a = WrappedGSMemory();
	u8* const b = WrappedGSMemory();
	std::mt19937 rng(20261125);
	auto rnd = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
	auto refill = [&]() {
		for (size_t i = 0; i < SIZE; i += 4)
		{
			const u32 v = rng();
			std::memcpy(&a[i], &v, 4);
		}
	};
	int fails = 0, whole_block_cases = 0;
	const int N = 20000;
	double t_ref = 0, t_new = 0;
	for (int it = 0; it < N; it++)
	{
		if (it % 500 == 0)
			refill();
		const Fmt& f = fmts[it % 8];
		// mostly page-aligned buffers (frame and depth buffers are), every fourth only block-aligned
		const u32 bp = (it % 4 == 0) ? static_cast<u32>(rnd(0, GS_MAX_BLOCKS - 1)) : static_cast<u32>(rnd(0, GS_MAX_PAGES - 1)) * 32u;
		const u32 bw = static_cast<u32>(rnd(1, 16)); // in 64-pixel units, like FBW
		const GSOffset off(*f.swz, bp, bw, f.psm);
		const int W = static_cast<int>(bw) * 64;
		int l, t, r, btm;
		switch (it % 5)
		{
			case 0: l = rnd(0, 7); t = rnd(0, 7); r = W - rnd(0, 7); btm = rnd(200, 512) - rnd(0, 7); break; // nearly a full screen
			case 1: l = rnd(0, W - 1); t = rnd(0, 511); r = std::min(W, l + rnd(1, 40)); btm = std::min(512, t + rnd(1, 40)); break; // small
			case 2: l = 0; t = rnd(1, 300); r = W; btm = std::min(512, t + rnd(1, 200)); break; // full width, an offset top
			case 3: l = rnd(0, 63) & ~7; t = rnd(0, 63) & ~7; r = std::min(W, (l + rnd(8, W)) & ~7); btm = std::min(512, t + (rnd(8, 448) & ~7)); break; // 8-aligned
			default: l = rnd(0, W - 1); t = rnd(0, 511); r = rnd(l + 1, W); btm = rnd(t + 1, 512); break; // anything
		}
		if (r <= l || btm <= t)
			continue;
		const GSVector2i bs = f.bits == 16 ? GSVector2i(16, 8) : GSVector2i(8, 8);
		if (((l + bs.x - 1) & ~(bs.x - 1)) < (r & ~(bs.x - 1)) && ((t + bs.y - 1) & ~(bs.y - 1)) < (btm & ~(bs.y - 1)))
			whole_block_cases++;
		std::memcpy(b, a, SIZE);
		const int masks = rnd(0, 3); // 0: no mask; else a random one
		auto t0 = std::chrono::steady_clock::now();
		if (f.bits == 16)
		{
			const u16 keep = masks ? static_cast<u16>(rng()) : 0;
			const u16 value = static_cast<u16>(rng()) & ~keep;
			Reference<u16>(reinterpret_cast<u16*>(a), off, l, t, r, btm, value, keep);
			auto t1 = std::chrono::steady_clock::now();
			GSClearRect::Clear<u16>(reinterpret_cast<u16*>(b), off, bs, l, t, r, btm, value, keep);
			t_ref += std::chrono::duration<double>(t1 - t0).count();
			t_new += std::chrono::duration<double>(std::chrono::steady_clock::now() - t1).count();
		}
		else
		{
			u32 keep = masks ? static_cast<u32>(rng()) : 0;
			if (f.bits == 24)
				keep |= 0xff000000u;
			const u32 value = (f.bits == 24 ? (rng() & 0xffffffu) : static_cast<u32>(rng())) & ~keep;
			Reference<u32>(reinterpret_cast<u32*>(a), off, l, t, r, btm, value, keep);
			auto t1 = std::chrono::steady_clock::now();
			GSClearRect::Clear<u32>(reinterpret_cast<u32*>(b), off, bs, l, t, r, btm, value, keep);
			t_ref += std::chrono::duration<double>(t1 - t0).count();
			t_new += std::chrono::duration<double>(std::chrono::steady_clock::now() - t1).count();
		}
		if (std::memcmp(a, b, SIZE) != 0)
		{
			size_t i = 0;
			while (a[i] == b[i])
				i++;
			if (fails < 10)
				std::printf("FAIL %s bp %u bw %u rect %d,%d-%d,%d: first difference at byte %zu\n", f.name, bp, bw, l, t, r, btm, i);
			fails++;
			std::memcpy(a, b, SIZE); // go on from the same memory
		}
	}
	std::printf("%d cases (%d with whole blocks), %d failed; per-pixel %.2f s, blocks %.2f s (%.1fx)\n", N, whole_block_cases, fails,
		t_ref, t_new, t_ref / std::max(t_new, 1e-9));

	// A Guitar Hero III-sized clear: 640x448 that isn't page aligned (it starts one block row down), 24-bit depth and 32-bit colour.
	for (const Fmt* f : {&fmts[3], &fmts[0]})
	{
		const GSOffset off(*f->swz, 0x2000, 10, f->psm);
		const u32 keep = f->bits == 24 ? 0xff000000u : 0u;
		const int reps = 200;
		auto t0 = std::chrono::steady_clock::now();
		for (int i = 0; i < reps; i++)
			Reference<u32>(reinterpret_cast<u32*>(a), off, 0, 8, 640, 456, 0x123456u & ~keep, keep);
		auto t1 = std::chrono::steady_clock::now();
		for (int i = 0; i < reps; i++)
			GSClearRect::Clear<u32>(reinterpret_cast<u32*>(b), off, GSVector2i(8, 8), 0, 8, 640, 456, 0x123456u & ~keep, keep);
		auto t2 = std::chrono::steady_clock::now();
		const double us_ref = std::chrono::duration<double, std::micro>(t1 - t0).count() / reps;
		const double us_new = std::chrono::duration<double, std::micro>(t2 - t1).count() / reps;
		std::printf("640x448 %s clear one block row down: per-pixel %.0f us, blocks %.0f us (%.1fx)\n", f->name, us_ref, us_new, us_ref / us_new);
	}
	return fails ? 1 : 0;
}
