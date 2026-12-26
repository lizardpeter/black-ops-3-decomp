// LUI/LUI_CustomElements_Compass.cpp, Microsoft Store.
#include "universal/dvar.h"

struct CompassClientColors
{
	char unknown[0x50];
	float first[4];
	char unknown60[4];
	float second[4];
	char unknown74[0xB8];
};
static_assert(sizeof(CompassClientColors) == 300, "CompassClientColors");

extern CompassClientColors unk_1599AE1E0[];
extern const dvar_t *unk_14377B528, *unk_1437B7B18, *unk_1437B7B00, *unk_1437B7B10;
extern const dvar_t *unk_1437B7AF8, *unk_1437B7AD8;
extern float unk_14A2165CC;

// 142135780
void sub_142135780(int client, int selector, float *rgba, bool keepAlpha)
{
	float alpha = rgba[3];
	const float *color = nullptr;
	if (selector == 1)
		color = unk_1599AE1E0[client].first;
	else if (selector == 2)
		color = unk_1599AE1E0[client].second;
	for (int i = 0; i < 4; ++i)
		rgba[i] = color ? color[i] : 1.0f;
	if (keepAlpha)
		rgba[3] = alpha;
}

// 142137340
bool sub_142137340(int mode, float *width, float *height, const float *size)
{
	if (mode)
	{
		*width = Dvar_GetFloat(unk_14377B528);
		float h = Dvar_GetFloat(unk_1437B7B18);
		*width = *width * 0.33f + *width;
		*height = h * 0.33f + h;
	}
	else if (size[0] >= 5.0f && size[1] >= 5.0f)
	{
		*width = size[0];
		*height = size[1];
		return true;
	}
	else
	{
		*width = Dvar_GetFloat(unk_1437B7B00);
		*height = Dvar_GetFloat(unk_1437B7B10);
	}
	return false;
}

// 142137430. An unordered difference also selects the client value.
float sub_142137430(const char *client)
{
	float base = Dvar_GetFloat(unk_1437B7AF8);
	float scale = base * 0.4f + unk_14A2165CC * base;
	float minimum = Dvar_GetFloat(unk_1437B7AD8) * *(const float *)(client + 0x2E7590);
	return (scale - minimum >= 0.0f ? scale : minimum) * 0.5f;
}
