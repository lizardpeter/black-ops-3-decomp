// gfx_d3d/r_wavewater.h: the water quadtree and its simulation grids. Names from the PS4 build.
#pragma once

#include <stddef.h>

struct WaveWaterFillSet
{
	short count;
	short coords[3];
	short target;
};

struct WaveWaterGrid
{
	float height[40 * 40];
	float lastHeight[40 * 40];
	unsigned char obstruction[40 * 40];
	WaveWaterFillSet fillSets[1024];
	int fillSetCount;
	float minZ, maxZ;
};
static_assert(offsetof(WaveWaterGrid, fillSets) == 0x3840 && offsetof(WaveWaterGrid, fillSetCount) == 0x6040, "WaveWaterGrid");

struct QNode
{
	QNode *children[4];
	QNode *parent;
	WaveWaterGrid *grid;
	float mins[3], maxs[3];
	int obstruction;
};
static_assert(sizeof(QNode) == 0x50 && offsetof(QNode, grid) == 0x28, "QNode");

WaveWaterFillSet *sub_141E0ABB0(WaveWaterFillSet *set);
QNode *GetNeighborNode(QNode *node, int dir);
char *sub_141E0AC80(char *entry);
void sub_141E0AED0(QNode *node, WaveWaterGrid **neighbors);
bool sub_141E0DA30(const float *point, const float *polygon, int count);
void R_CopyGridHeights(QNode *node);
void R_FillInObstructionsRecursive(QNode *node);
void sub_141E0E770(WaveWaterGrid *grid, WaveWaterGrid *const *neighbors);

struct GfxWaveWaterDiskNode
{
	int children[4];
	int unknown10;
	float mins[2], maxs[2];
	int obstruction;
};
static_assert(sizeof(GfxWaveWaterDiskNode) == 0x28, "GfxWaveWaterDiskNode");

QNode *sub_141E0ACA0();
void R_CreateRuntimeQuadTreeRecursive(const char *waterCommon, const GfxWaveWaterDiskNode *src, QNode *dest);
void sub_141E0F0E0(QNode *node);
void R_FreeNodeBranch(QNode *node);

int r_wavewater_updateCallback(char *batch);
int r_wavewater_grid_updateCallback(char *batch);
int r_wavewater_draw_nodeCallback(char *batch);
void sub_141E12E00();
bool R_WaveWaterGetHeight(const float *point, int index, float *height);
bool sub_141E11320(QNode *node, const float *point, float *height);
void sub_141E0F8B0(WaveWaterGrid *grid, const float *kernel, float *result);
void sub_141E0FA80(WaveWaterGrid *grid, const float *result, float delta, float damping, float cell, float depth);
void R_WaveWaterComputeBoundsRecursive(QNode *node);
void sub_141E16CC0(void *operation, QNode *const *node);
