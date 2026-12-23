// glass/glass_renderer.h (reconstructed: the constructor, 142669A90). Names of the classes from the PS4 builds.
#pragma once

struct GlassRenderer;

// A map's glass (PS4: Glasses). Field names descriptive.
struct Glasses
{
	char unknown00[8];
	unsigned int count;            // +0x08
	const char *glasses;           // +0x10 0x88 bytes each
	char unknown18[0x20];
	unsigned int groupCount;       // +0x38 how much of everything to have room for
	unsigned int shardCount;       // +0x3C
	unsigned int physicsCount;     // +0x40
	int heapSize;                  // +0x44
	int outlineCount;              // +0x48
	int blockCount;                // +0x4C
	unsigned int vertexCount;      // +0x50
	int indexCount;                // +0x54
};
static_assert(__builtin_offsetof(Glasses, groupCount) == 0x38 && __builtin_offsetof(Glasses, indexCount) == 0x54, "Glasses");

void *GlassRenderer_Construct(GlassRenderer *self, const Glasses *glasses);
