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

struct SkylinePlacement
{
	PackedBin bin;
	int segmentWidth;
	int top;
	int index;
};

OnlineBinPacker *sub_141D9C070(OnlineBinPacker *packer, int width, int height, SkylineSegment *skyline);
bool sub_141D9C1E0(const OnlineBinPacker *packer, int index, int width, int height, SkylinePlacement *best);
void sub_141D9C2C0(OnlineBinPacker *packer, const SkylinePlacement *placement, int width, int height);
OnlineBinPacker *sub_141D9C490(OnlineBinPacker *packer, unsigned int flags);
