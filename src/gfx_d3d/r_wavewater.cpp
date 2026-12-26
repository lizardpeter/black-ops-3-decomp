// Water grids and their neighbours in the quadtree. Names from PS4 gfx_d3d/r_wavewater.cpp.

#include <string.h>

#include "gfx_d3d/r_wavewater.h"
#include "universal/sys_critsect.h"

// 141E0ABB0
WaveWaterFillSet *sub_141E0ABB0(WaveWaterFillSet *set)
{
	set->count = 0;
	return set;
}

// 141E0ABC0
// Directions 0/1 change the high bit of the child index, 2/3 the low bit. Crossing the edge of
// this group takes the opposite child in the adjacent parent, if that parent has children.
QNode *GetNeighborNode(QNode *node, int dir)
{
	QNode *parent = node->parent;
	if (!parent)
		return nullptr;

	int index = 0;
	for (int i = 0; i < 4; ++i)
		if (parent->children[i] == node)
		{
			index = i;
			break;
		}
	const int bit = 2 - (dir >> 1);
	const int step = (dir & 1) ? bit : -bit;
	if ((index & bit) == ((dir & 1) ? 0 : bit))
		return parent->children[index + step];
	QNode *neighbor = GetNeighborNode(parent, dir);
	return neighbor ? neighbor->children[index - step] : nullptr;
}

// 141E0AC80  256 temporary entries of 0x30 bytes in 141E12CE0, last two bytes untouched
char *sub_141E0AC80(char *entry)
{
	memset(entry, 0, 0x2E);
	return entry;
}

// 141E0AED0
// The diagonal paths go through directions 3 and 2 first. Going the other way can reach a different
// result when a neighbouring branch is shallower.
void sub_141E0AED0(QNode *node, WaveWaterGrid **neighbors)
{
	QNode *a = GetNeighborNode(node, 3);
	QNode *b = GetNeighborNode(node, 2);
	QNode *c = GetNeighborNode(node, 0);
	QNode *d = GetNeighborNode(node, 1);
	QNode *around[8] = {
		a ? GetNeighborNode(a, 0) : nullptr, a, a ? GetNeighborNode(a, 1) : nullptr,
		c, d,
		b ? GetNeighborNode(b, 0) : nullptr, b, b ? GetNeighborNode(b, 1) : nullptr
	};
	for (int i = 0; i < 8; ++i)
		neighbors[i] = around[i] ? around[i]->grid : nullptr;
}

// 141E0DA30  Half-plane test used by the water polygon overlap test. Points on the boundary pass.
bool sub_141E0DA30(const float *point, const float *polygon, int count)
{
	for (int i = 0; i < count; ++i)
	{
		const float *a = polygon + 2 * i;
		const float *b = polygon + 2 * ((i + 1) % count);
		if ((point[1] - a[1]) * (b[0] - a[0]) - (point[0] - a[0]) * (b[1] - a[1]) < 0.0f)
			return false;
	}
	return true;
}


// 141E0F6E0
void R_CopyGridHeights(QNode *node)
{
	if (node->grid)
	{
		WaveWaterGrid *neighbors[8];
		sub_141E0AED0(node, neighbors);
		sub_141E0E770(node->grid, neighbors);
	}
	if (node->children[0])
		for (QNode *child : node->children)
			R_CopyGridHeights(child);
}

// 141E0F760
void R_FillInObstructionsRecursive(QNode *node)
{
	if (WaveWaterGrid *grid = node->grid)
	{
		for (int i = 0; i < grid->fillSetCount; ++i)
		{
			const WaveWaterFillSet &set = grid->fillSets[i];
			if (set.count)
			{
				float sum = 0.0f;
				for (int j = 0; j < set.count; ++j)
					sum += grid->height[set.coords[j]];
				grid->height[set.target] = sum * 0.5f / (float)set.count;
			}
		}
	}
	if (node->children[0])
		for (QNode *child : node->children)
			R_FillInObstructionsRecursive(child);
}

// 141E0E770
// Copy the four-cell margin from the 32 by 32 interiors of the eight neighbours, clearing missing ones.
// The neighbour array runs left to right from the high-y edge to the low-y edge.
void sub_141E0E770(WaveWaterGrid *grid, WaveWaterGrid *const *neighbors)
{
	for (int y = 1; y >= -1; --y)
	{
		for (int x = -1; x <= 1; ++x)
		{
			if (!x && !y)
				continue;
			const WaveWaterGrid *other = *neighbors++;
			const int left = x < 0 ? 0 : x ? 36 : 4;
			const int bottom = y < 0 ? 0 : y ? 36 : 4;
			const int width = x ? 4 : 32;
			const int height = y ? 4 : 32;
			for (int row = 0; row < height; ++row)
			{
				const int start = 40 * (bottom + row) + left;
				if (other)
					memcpy(grid->height + start, other->height + (start - 32 * (x + 40 * y)), width * sizeof(float));
				else
					memset(grid->height + start, 0, width * sizeof(float));
			}
		}
	}
}

extern QNode *unk_1548A2C78;  // free nodes, linked through the first child slot
extern int unk_1548A2C80;
extern int unk_148C83008;
extern WaveWaterGrid *unk_1548A2C60;
extern int unk_1548A2C68;
extern int unk_148C84014;

// 141E0ACA0
QNode *sub_141E0ACA0()
{
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, 0x71, SCOPED_CRITSECT_NORMAL);
	QNode *node = unk_1548A2C78;
	if (node)
	{
		++unk_1548A2C80;
		unk_1548A2C78 = node->children[0];
	}
	ScopedCriticalSection_Destruct(&lock);
	++unk_148C83008;
	memset(node, 0, sizeof(*node));  // the game assumes the pool has not run out
	return node;
}

// 141E0D970
void R_CreateRuntimeQuadTreeRecursive(const char *waterCommon, const GfxWaveWaterDiskNode *src, QNode *dest)
{
	memcpy(dest->mins, src->mins, sizeof(src->mins));
	memcpy(dest->maxs, src->maxs, sizeof(src->maxs));
	dest->mins[2] = dest->maxs[2] = 0.0f;
	dest->obstruction = src->obstruction;
	if (src->children[0] >= 0)
	{
		for (int i = 0; i < 4; ++i)
		{
			QNode *child = sub_141E0ACA0();
			child->parent = dest;
			dest->children[i] = child;
		}
		for (int i = 0; i < 4; ++i)
		{
			const auto *nodes = *(const GfxWaveWaterDiskNode *const *)(waterCommon + 0x20);
			R_CreateRuntimeQuadTreeRecursive(waterCommon, nodes + src->children[i], dest->children[i]);
		}
	}
}

// 141E0F0E0
void sub_141E0F0E0(QNode *node)
{
	if (WaveWaterGrid *grid = node->grid)
	{
		ScopedCriticalSection lock;
		ScopedCriticalSection_Construct(&lock, 0x70, SCOPED_CRITSECT_NORMAL);
		--unk_148C84014;
		*(WaveWaterGrid **)grid = unk_1548A2C60;
		--unk_1548A2C68;
		unk_1548A2C60 = grid;
		ScopedCriticalSection_Destruct(&lock);
		node->grid = nullptr;
	}
}

// 141E0F1C0
void R_FreeNodeBranch(QNode *node)
{
	sub_141E0F0E0(node);
	if (node->children[0])
	{
		for (QNode *&child : node->children)
		{
			R_FreeNodeBranch(child);
			child = nullptr;
		}
	}
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, 0x71, SCOPED_CRITSECT_NORMAL);
	--unk_148C83008;
	node->children[0] = unk_1548A2C78;
	--unk_1548A2C80;
	unk_1548A2C78 = node;
	ScopedCriticalSection_Destruct(&lock);
}
