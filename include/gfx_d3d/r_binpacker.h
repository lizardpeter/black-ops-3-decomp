// The skyline packer used by the font cache and UI3D. The PS4 builds name it OnlineBinPacker.
#pragma once

struct SkylineSegment
{
	int x, y, width;
};

struct PackedBin
{
	int x, y;
	bool rotated;
};

struct OnlineBinPacker
{
	const void *vtable;
	int width, height;
	SkylineSegment *skyline;  // +0x10
	int count;
	bool allocated;
};
static_assert(sizeof(OnlineBinPacker) == 0x20 && sizeof(PackedBin) == 12, "OnlineBinPacker");

bool OnlineBinPacker_Pack(OnlineBinPacker *packer, int width, int height, PackedBin *out);
