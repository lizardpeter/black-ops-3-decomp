// Water grids and their neighbours in the quadtree. Names from PS4 gfx_d3d/r_wavewater.cpp.

#include <math.h>
#include <string.h>
#include <emmintrin.h>

#include "gfx_d3d/r_wavewater.h"
#include "gfx_d3d/rb_postfx.h"
#include "universal/dvar.h"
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

extern char unk_143112F50[];
extern QNode *s_rootNodes[];
void jqFreeBatchData(void *queue, void *input);
void R_WaveWaterUpdateCmd(const char *cmd);
void sub_141E0C1F0(QNode *node, const char *first, const char *second);

// Small jobs store the command directly in the batch. The size is read again after executing it.
static bool ExternalInput(const char *batch)
{
	return *(const unsigned int *)(*(const char *const *)(batch + 0x18) + 8) > 0xD0;
}

static char *Command(char *batch)
{
	return ExternalInput(batch) ? *(char **)batch : batch + 0x24;
}

static void Finish(char *batch)
{
	if (ExternalInput(batch))
		jqFreeBatchData(unk_143112F50, *(void **)batch);
}

// 141E12C90
int r_wavewater_updateCallback(char *batch)
{
	R_WaveWaterUpdateCmd(Command(batch));
	Finish(batch);
	return 0;
}

// 141E12CE0
int r_wavewater_grid_updateCallback(char *batch)
{
	const char *cmd = Command(batch);
	float result[40 * 40];
	sub_141E0F8B0(*(WaveWaterGrid *const *)cmd, *(const float *const *)(cmd + 8), result);
	const float *params = (const float *)(cmd + 0x10);
	sub_141E0FA80(*(WaveWaterGrid *const *)cmd, result, params[0], params[1], params[2], params[3]);
	Finish(batch);
	return 0;
}

// 141E12DA0
int r_wavewater_draw_nodeCallback(char *batch)
{
	const char *cmd = Command(batch);
	sub_141E0C1F0(*(QNode *const *)cmd, cmd + 8, cmd + 0x38);
	Finish(batch);
	return 0;
}

static char *WaterAt(int index)
{
	return *(char **)(unk_1486EFDA0 + 0x5E8) + index * 0xC0;
}

// 141E12E00  Reset wave generators when time jumps
void sub_141E12E00()
{
	for (int i = 0; i < *(const int *)(unk_1486EFDA0 + 0x5E4); ++i)
	{
		const char *water = WaterAt(i);
		for (int j = 0; j < *(const int *)(water + 0x88); ++j)
		{
			char *generator = *(char *const *)(water + 0x90) + j * 0x48;
			memset(generator + 0x24, 0, 12);
			memset(generator + 0x38, 0, 8);
		}
	}
}

// 141E14430
bool R_WaveWaterGetHeight(const float *point, int index, float *height)
{
	QNode *root = s_rootNodes[index];
	const float *base = (const float *)WaterAt(index);
	if (!root)
	{
		*height = *base;
		return true;
	}
	*height = 0.0f;
	const float x = point[0], y = point[1];
	if (root->mins[0] > x || root->mins[1] > y || x > root->maxs[0] || y > root->maxs[1])
		return false;
	const float xy[2] = {x, y};
	if (!sub_141E11320(root, xy, height))
		return false;
	*height += *base;
	return true;
}

static float ClampGridCoord(float x)
{
	x = x < 32.0f ? x : 32.0f;
	return x < 0.0f ? 0.0f : x;
}

// 141E11320  Add the bilinear sample at each resolution, stopping at the finest available grid.
bool sub_141E11320(QNode *node, const float *point, float *height)
{
	while (node->obstruction)
	{
		const float cell = (node->maxs[0] - node->mins[0]) * (1.0f / 32.0f);
		float x = (point[0] - node->mins[0]) / cell;
		float y = (point[1] - node->mins[1]) / cell;
		const WaveWaterGrid *grid = node->grid;
		if (grid)
		{
			x = ClampGridCoord(x);
			y = ClampGridCoord(y);
			const int col = (int)floorf(x), row = (int)floorf(y);
			const int index = col + 4 + (row + 4) * 40;
			const unsigned char *mask = grid->obstruction + index;
			if (mask[0] == 127 && mask[1] == 127 && mask[40] == 127 && mask[41] == 127)
				return false;

			const float *h = grid->height + index;
			const float tx = x - col, ty = y - row;
			const float a = h[0] * (1.0f - tx) + h[1] * tx;
			const float b = h[40] * (1.0f - tx) + h[41] * tx;
			*height = (1.0f - ty) * a + ty * b + *height;
		}
		QNode *child = node->children[(x >= 16.0f ? 2 : 0) + (y >= 16.0f)];
		if (!child || (!child->grid && node->grid))
			return true;
		node = child;
	}
	return false;
}

// 141E0F8B0  Each off-centre weight is shared by four taps related by quarter rotations.
void sub_141E0F8B0(WaveWaterGrid *grid, const float *kernel, float *result)
{
	for (int row = 4; row < 36; ++row)
	{
		for (int col = 4; col < 36; col += 4)
		{
			const int index = row * 40 + col;
			const float *h = grid->height + index;
			__m128 sum = _mm_loadu_ps(h);
			for (int x = 1; x <= 3; ++x)
			{
				for (int y = 0; y <= 3; ++y)
				{
					const int a = x - y * 40;
					const int b = y + x * 40;
					__m128 taps = _mm_add_ps(_mm_loadu_ps(h + a), _mm_loadu_ps(h + b));
					taps = _mm_add_ps(taps, _mm_loadu_ps(h - b));
					taps = _mm_add_ps(taps, _mm_loadu_ps(h - a));
					sum = _mm_add_ps(_mm_mul_ps(taps, _mm_set1_ps(kernel[y * 4 + x])), sum);
				}
			}
			_mm_storeu_ps(result + index, sum);
		}
	}
}

extern const dvar_t *unk_1486BF270;
extern const __m128 unk_14C752A00;

// 141E0FA80  Advance the wave equation over the interior of the grid.
void sub_141E0FA80(WaveWaterGrid *grid, const float *result, float delta, float damping, float cell, float depth)
{
	const float k = 6.2831855f / (cell * 5.0f);
	const float speedSq = tanhf(k * depth) * 386.22067f / k;
	const float scale = speedSq * delta * delta / (cell * cell);
	const float drag = delta * damping;
	const float inv = 1.0f / (drag + 1.0f);
	const float factor = Dvar_GetBool(unk_1486BF270) ? drag + 2.0f : 2.0f - drag;
	const __m128 now = _mm_set1_ps(factor * inv - 1.0f);
	const __m128 prev = _mm_set1_ps(inv);
	const __m128 wave = _mm_set1_ps(inv * scale);
	__m128 high = _mm_set1_ps(-100000.0f);
	__m128 low = _mm_set1_ps(100000.0f);
	for (int row = 4; row < 36; ++row)
	{
		for (int col = 4; col < 36; col += 4)
		{
			const int i = row * 40 + col;
			__m128i mask = _mm_loadu_si128((const __m128i *)(grid->obstruction + i));
			mask = _mm_unpacklo_epi8(_mm_setzero_si128(), mask);
			mask = _mm_unpacklo_epi8(_mm_setzero_si128(), mask);
			__m128 blocked = _mm_cvtepi32_ps(_mm_srai_epi32(mask, 24));
			__m128 free = _mm_sub_ps(unk_14C752A00, _mm_min_ps(blocked, unk_14C752A00));
			__m128 h = _mm_loadu_ps(grid->height + i);
			__m128 old = _mm_loadu_ps(grid->lastHeight + i);
			_mm_storeu_ps(grid->lastHeight + i, h);
			__m128 change = _mm_sub_ps(_mm_mul_ps(now, h), _mm_mul_ps(prev, old));
			change = _mm_sub_ps(change, _mm_mul_ps(wave, _mm_loadu_ps(result + i)));
			__m128 next = _mm_add_ps(_mm_mul_ps(change, free), h);
			_mm_storeu_ps(grid->height + i, next);
			high = _mm_max_ps(high, next);
			low = _mm_min_ps(low, next);
		}
	}
	high = _mm_max_ps(high, _mm_movehl_ps(high, high));
	low = _mm_min_ps(low, _mm_movehl_ps(low, low));
	grid->minZ = _mm_cvtss_f32(_mm_min_ss(low, _mm_shuffle_ps(low, low, 0x55)));
	grid->maxZ = _mm_cvtss_f32(_mm_max_ss(high, _mm_shuffle_ps(high, high, 0x55)));
}

// 141E111E0  Child displacements are relative to the parent's surface.
void R_WaveWaterComputeBoundsRecursive(QNode *node)
{
	if (node->children[0])
		for (QNode *child : node->children)
			R_WaveWaterComputeBoundsRecursive(child);

	node->mins[2] = node->grid ? node->grid->minZ : 0.0f;
	node->maxs[2] = node->grid ? node->grid->maxZ : 0.0f;
	if (node->children[0])
	{
		float low = 0.0f, high = 0.0f;
		for (QNode *child : node->children)
		{
			if (!(child->mins[2] - low >= 0.0f))
				low = child->mins[2];
			if (!(high - child->maxs[2] >= 0.0f))
				high = child->maxs[2];
		}
		node->mins[2] = low + node->mins[2];
		node->maxs[2] = high + node->maxs[2];
	}
}

// 141E16CC0  Zero both height buffers, leaving obstruction data intact.
void sub_141E16CC0(void *operation, QNode *const *node)
{
	QNode *n = *node;
	if (n->grid)
	{
		memset(n->grid->height, 0, sizeof(n->grid->height));
		memset(n->grid->lastHeight, 0, sizeof(n->grid->lastHeight));
	}
}
