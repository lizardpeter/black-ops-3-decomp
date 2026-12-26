// Water grids and their neighbours in the quadtree. Names from PS4 gfx_d3d/r_wavewater.cpp.

#include <string.h>

#include "gfx_d3d/r_wavewater.h"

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

void sub_141E0E770(WaveWaterGrid *grid, WaveWaterGrid *const *neighbors);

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
