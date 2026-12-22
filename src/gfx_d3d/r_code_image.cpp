// The pool of images the code makes while the game runs. Source path and names from the PS4 builds
// (gfx_d3d/r_code_image.cpp).

#include "gfx_d3d/r_code_image.h"

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_state.h"

// 141D7FCD0  gfx_d3d/r_code_image.cpp
// Once a frame: an image that releases itself and has not been used for more than five frames is given up, and the
// textures of images given up three frames ago are released. PS4: R_CodeImage_Update.
void R_CodeImage_Update()
{
	GfxCodeImage *images = (GfxCodeImage *)unk_150013CC0;
	for (unsigned int i = 0; i < CODE_IMAGE_COUNT; i++)
	{
		GfxCodeImage *codeImage = &images[i];
		if (codeImage->used && (codeImage->flags & CODE_IMAGE_AUTO_RELEASE) && codeImage->lastUsed + 5 < unk_14A332A70)
		{
			codeImage->name[0] = '\0';
			codeImage->used = 0;
			codeImage->releaseFrame = unk_14A332A70 + 3;
		}
		if (!codeImage->releaseFrame || codeImage->releaseFrame > unk_14A332A70)
			continue;
		sub_141DD3730(codeImage->image.texture, MEMORY_TEXTURES);
		if (codeImage->targetView)
		{
			ComCall<unsigned long>(codeImage->targetView, UNK_Release);
			codeImage->targetView = nullptr;
		}
		ComCall<unsigned long>(codeImage->image.texture, UNK_Release);
		codeImage->image.texture = nullptr;
		codeImage->releaseFrame = 0;
	}
}
