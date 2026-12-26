// OnlineBinPacker in PS4 gfx_d3d/r_fontcache.cpp. The PC packer tries just the requested orientation.
// The skyline is a left-to-right list of horizontal segments. Its initial segment spans the entire texture.

#include "gfx_d3d/r_binpacker.h"

extern const void *const unk_142F28F48[];
void sub_142CFDB50(void *memory, unsigned long long size);

// 141D9C070
OnlineBinPacker *sub_141D9C070(OnlineBinPacker *packer, int width, int height, SkylineSegment *skyline)
{
	packer->vtable = unk_142F28F48;
	packer->width = width;
	packer->height = height;
	packer->skyline = skyline;
	if (!skyline)
		packer->skyline = new SkylineSegment[width ? width : 1];
	packer->allocated = !skyline;
	packer->skyline[0] = {0, 0, width};
	packer->count = 1;
	return packer;
}

// 141D9C1E0
// Prefer the lowest top edge, then the narrowest starting segment. An exact fit on the far edge fails.
bool sub_141D9C1E0(const OnlineBinPacker *packer, int index, int width, int height, SkylinePlacement *best)
{
	const SkylineSegment &first = packer->skyline[index];
	if (first.x + width >= packer->width)
		return false;
	int y = first.y;
	for (int i = index; width > 0; ++i)
	{
		if (i > packer->count)
			return false;
		const SkylineSegment &segment = packer->skyline[i];
		if (segment.y > y)
			y = segment.y;
		if (y + height >= packer->height)
			return false;
		width -= segment.width;
	}
	const int top = y + height;
	if (top > best->top || (top == best->top && first.width >= best->segmentWidth))
		return false;
	best->top = top;
	best->segmentWidth = first.width;
	best->bin.x = first.x;
	best->bin.y = y;
	best->index = index;
	return true;
}

// 141D9C2C0
// Make room for the new top edge, coalescing its neighbours and cutting the remainder off the next segment.
void sub_141D9C2C0(OnlineBinPacker *packer, const SkylinePlacement *placement, int width, int height)
{
	SkylineSegment *skyline = packer->skyline;
	const int top = placement->bin.y + height;
	int start = placement->index;
	while (start > 1 && skyline[start - 1].y == top)
		width += skyline[--start].width;

	int end = start;
	int remaining = width;
	while (end < packer->count)
	{
		const SkylineSegment &segment = skyline[end];
		if (segment.width > remaining)
		{
			if (segment.y != top)
				break;
			width += segment.width;
		}
		remaining -= segment.width;
		++end;
	}
	if (end == start)
	{
		for (int i = packer->count; i > start; --i)
			skyline[i] = skyline[i - 1];
		++packer->count;
	}
	else if (end > start + 1)
	{
		const int removed = end - start - 1;
		packer->count -= removed;
		for (int i = start + 1; i < packer->count; ++i)
			skyline[i] = skyline[i + removed];
	}
	skyline[start].y = top;
	skyline[start].width = width;
	SkylineSegment &next = skyline[start + 1];
	const int overlap = skyline[start].x + width - next.x;
	next.x += overlap;
	next.width -= overlap;
}

// 141D9C100
bool OnlineBinPacker_Pack(OnlineBinPacker *packer, int width, int height, PackedBin *out)
{
	SkylinePlacement best = {};
	best.segmentWidth = 0x7FFFFFFF;
	best.top = 0x7FFFFFFF;
	best.index = -1;
	for (int i = 0; i < packer->count; ++i)
		if (sub_141D9C1E0(packer, i, width, height, &best))
			best.bin.rotated = false;
	if (best.index < 0)
		return false;
	sub_141D9C2C0(packer, &best, width, height);
	*out = best.bin;
	return true;
}

// 141D9C490
OnlineBinPacker *sub_141D9C490(OnlineBinPacker *packer, unsigned int flags)
{
	packer->vtable = unk_142F28F48;
	if (packer->allocated)
		delete[] packer->skyline;
	if (flags & 1)
		sub_142CFDB50(packer, sizeof(*packer));
	return packer;
}
