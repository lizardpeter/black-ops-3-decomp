// UI3D windows share a 3072 by 1680 texture, with two texels of padding on each side.

#include "gfx_d3d/r_ui3d.h"

// 141E09110
void R_UI3D_PackWindow(int windowIndex)
{
	if ((unsigned int)windowIndex >= 126)
		return;
	Ui3dTextureWindow &window = g_ui3d_windows[windowIndex];
	if (window.packed || (!window.texelWidth && !window.texelHeight))
		return;
	PackedBin bin;
	if (OnlineBinPacker_Pack(&unk_143141910, window.texelWidth + 4, window.texelHeight + 4, &bin))
	{
		window.x = bin.x + 2;
		window.y = bin.y + 2;
		window.width = window.texelWidth;
		window.height = window.texelHeight;
		window.normX = (float)window.x / 3072.0f;
		window.normY = (float)window.y / 1680.0f;
		window.packed = true;
	}
}

static float NormalizedSize(float value)
{
	return value <= 0.0f ? 0.0f : value >= 1.0f ? 1.0f : value;
}

// 141E09EB0
void R_UI3D_SetupTextureWindow(int windowIndex, int texelWidth, int texelHeight)
{
	if ((unsigned int)windowIndex >= 126)
		return;
	Ui3dTextureWindow &window = g_ui3d_windows[windowIndex];
	if (window.texelWidth == texelWidth && window.texelHeight == texelHeight)
		return;
	window.texelWidth = texelWidth;
	window.texelHeight = texelHeight;
	window.packed = false;
	window.normW = NormalizedSize((float)texelWidth / 3072.0f);
	window.normH = NormalizedSize((float)texelHeight / 1680.0f);

	ScreenPlacement &place = window.scrPlace;
	for (int axis = 0; axis < 2; ++axis)
	{
		const float size = (float)(axis ? texelHeight : texelWidth);
		const float virtualSize = axis ? 480.0f : 640.0f;
		place.realViewportBase[axis] = 0.0f;
		place.virtualViewableMin[axis] = 0.0f;
		place.realViewableMin[axis] = 0.0f;
		place.virtualViewableMax[axis] = size;
		place.realViewableMax[axis] = size;
		place.realViewportSize[axis] = size;
		place.subScreen[axis] = 0.0f;
		place.scaleVirtualToFull[axis] = place.scaleVirtualToReal[axis] = size / virtualSize;
		place.scaleRealToVirtual[axis] = virtualSize / size;
	}
	place.hudSplitscreenScale = 1.0f;
}
