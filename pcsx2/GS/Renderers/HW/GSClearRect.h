// PS5 port (2026-11-25, AI-assisted): what GSRendererHW::ClearGSLocalMemory clears outside its page-aligned fast path, block
// by block. A clear writes one value, so a 256-byte block the rect covers completely is filled as a whole (the order of the
// pixels inside a block doesn't matter); only the pixels of partly covered blocks go through the per-pixel address. Before,
// all of that went pixel by pixel: Guitar Hero III's clears aren't page aligned, and 47% of its GS thread was in that loop in
// the 2.60 field samples (24-bit 63%, 32-bit 16% of it). Host test: ps5/coreorbis/tests/gsclear.
//
// Copyright (C) 2026 swordpdf
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "GS/GSLocalMemory.h"

namespace GSClearRect
{
	/// The pixels of [left, right) x [top, bottom) one by one: p = (p & keep) | value, where value has no bit of keep.
	template <typename T>
	inline void Pixels(T* vm, const GSOffset& off, int left, int top, int right, int bottom, T value, T keep)
	{
		for (int y = top; y < bottom; y++)
		{
			GSOffset::PAHelper pa = off.paMulti(0, y);
			for (int x = left; x < right; x++)
			{
				T& p = vm[pa.value(x)];
				p = static_cast<T>((p & keep) | value);
			}
		}
	}

	/// [left, right) x [top, bottom) of `off`'s buffer: every block it covers completely at once, the rest pixel by pixel.
	/// T: u32 for the 32- and 24-bit formats, u16 for the 16-bit ones; bs: the format's block size in pixels (8x8, 16x8).
	/// by_blocks false: all of it pixel by pixel, as before (flag gsclear_pixels, to compare).
	template <typename T>
	inline void Clear(T* vm, const GSOffset& off, const GSVector2i& bs, int left, int top, int right, int bottom, T value, T keep,
		bool by_blocks = true)
	{
		static_assert(sizeof(T) == 4 || sizeof(T) == 2);
		if (left >= right || top >= bottom)
			return;
		const int bx0 = (left + bs.x - 1) & ~(bs.x - 1);
		const int bx1 = right & ~(bs.x - 1);
		const int by0 = (top + bs.y - 1) & ~(bs.y - 1);
		const int by1 = bottom & ~(bs.y - 1);
		if (!by_blocks || bx0 >= bx1 || by0 >= by1)
		{
			Pixels(vm, off, left, top, right, bottom, value, keep); // no whole block in it (or asked)
			return;
		}
		Pixels(vm, off, left, top, right, by0, value, keep); // the rows above the whole blocks
		Pixels(vm, off, left, by1, right, bottom, value, keep); // the rows below them
		Pixels(vm, off, left, by0, bx0, by1, value, keep); // the columns to their left
		Pixels(vm, off, bx1, by0, right, by1, value, keep); // and to their right

		GSVector4i vvalue, vkeep;
		if constexpr (sizeof(T) == 4)
		{
			vvalue = GSVector4i(static_cast<int>(value));
			vkeep = GSVector4i(static_cast<int>(keep));
		}
		else
		{
			vvalue = GSVector4i::broadcast16(value);
			vkeep = GSVector4i::broadcast16(keep);
		}
		u8* const vm8 = reinterpret_cast<u8*>(vm);
		const int cols = (bx1 - bx0) / bs.x;
		const int rows = (by1 - by0) / bs.y;
		GSOffset::BNHelper bn = off.bnMulti(bx0, by0);
		for (int j = 0; j < rows; j++, bn.nextBlockY())
		{
			for (int i = 0; i < cols; i++, bn.nextBlockX())
			{
				GSVector4i* p = reinterpret_cast<GSVector4i*>(vm8 + (static_cast<size_t>(bn.value()) << 8)); // 256 bytes
				if (keep == 0)
				{
					for (int k = 0; k < 16; k++)
						p[k] = vvalue;
				}
				else
				{
					for (int k = 0; k < 16; k++)
						p[k] = (p[k] & vkeep) | vvalue;
				}
			}
		}
	}
} // namespace GSClearRect
