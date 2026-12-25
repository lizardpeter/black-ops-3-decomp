// How much of the window's size the scene is drawn at, as the game's first start works it out (part of 141DA9620).
#pragma once

namespace autodetect
{
// The size in steps of ten percent, 50 to 100, at which the window has no more than `width` x `height`; `percent` if lower
inline int LimitTo(float width, float height, int windowWidth, int windowHeight, int percent)
{
	const float down = height / (float)windowHeight;
	float scale = width / (float)windowWidth;
	if (down - scale < 0.0f)
		scale = down;
	if (1.0f - scale < 0.0f)
		scale = 1.0f;
	if (scale - 0.5f < 0.0f)
		scale = 0.5f;
	const int limit = (int)(scale * 10.0f) * 10;
	return limit <= percent ? limit : percent;
}

inline int ScenePercent(int width, int height, int megabytes, int processorClass, int cardClass, bool halfScale, int gpuCount)
{
	enum { AREA_4K = 0x7E9000, AREA_1440P_WIDE = 0x465000, AREA_1440P = 0x384000 };
	if (!processorClass)
		return halfScale ? 50 : LimitTo(1280.0f, 720.0f, width, height, 100);
	int percent = 100;
	if (cardClass == 0)
		percent = LimitTo(1536.0f, 864.0f, width, height, percent);
	else if (cardClass == 1)
		percent = LimitTo(1728.0f, 972.0f, width, height, percent);
	const int area = height * width;
	if (megabytes < 0x1200 && area >= AREA_4K)
		percent = percent <= 50 ? percent : 50;
	else if (megabytes < 0xA00 && area >= AREA_1440P_WIDE)
		percent = percent <= 50 ? percent : 50;
	else if (megabytes < 0x1200 && area >= AREA_1440P_WIDE)
		percent = percent <= 70 ? percent : 70;
	else if (area <= AREA_1440P)
		return percent;
	if (gpuCount == 1)
		percent = LimitTo(2560.0f, cardClass < 3 ? 1440.0f : 1920.0f, width, height, percent);
	return percent;
}
}
