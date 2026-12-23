// Assets whose data is streamed as a whole: what is made for the device when it has arrived, and let go of when it leaves. Source
// path from the PS4 builds (gfx_d3d/r_stream_wrapper.cpp); 141D6EEF0's file is not known.

#include "gfx_d3d/r_stream_wrapper.h"

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_resource_desc.h"

static void ReleaseTexture(void *view)
{
	if (view)
	{
		sub_141DD3730(view, MEMORY_TEXTURES);
		ComCall<unsigned long>(view, UNK_Release);
	}
}

// Makes an image's texture again from its pixels.
static void Remake(GfxImage *image)
{
	void *old = image->texture;
	image->texture = nullptr;
	sub_141DA6290(image);
	ReleaseTexture(old);
}

static void DropTexture(GfxImage *image)
{
	void *old = image->texture;
	image->texture = nullptr;
	ReleaseTexture(old);
}

// 141E05600  gfx_d3d/r_stream_wrapper.cpp
// An asset's data has arrived.
void sub_141E05600(unsigned char kind, void *asset)
{
	GfxImage *const *images = (GfxImage *const *)asset;
	switch (kind)
	{
	case STREAM_CUBES:
	{
		const GfxStreamedCubes *cubes = (const GfxStreamedCubes *)asset;
		cubes->image->pixels = cubes->data->pixels;
		sub_141D6F310(cubes, 1);
		break;
	}
	case STREAM_IMAGES:
		Remake(images[0]);
		Remake(images[1]);
		Remake(images[2]);
		break;
	case STREAM_BUFFER:
	{
		GfxStreamedBuffer *streamed = (GfxStreamedBuffer *)asset;
		const int level = streamed->level;
		int index = streamed->levelCount - 3 + level;
		if (index <= 0)
			index = 0;
		const char *data = streamed->data + streamed->offsets[index];
		if (data)
			R_CreateGfxBuffer(&streamed->buffer, GFX_BUFFER_IMMUTABLE, data, 4, streamed->counts[index], false, true);
		streamed->loadedLevel = level;
		break;
	}
	case STREAM_TEXTURES:
	{
		GfxStreamedTextures *t = (GfxStreamedTextures *)asset;
		const char *data = t->data;
		sub_141DEBAB0(&t->views[0], data + t->offsets[0], t->width, 1, t->rowPitch[0], DXGI_FORMAT_R32G32B32A32_FLOAT);
		sub_141DEBAB0(&t->views[1], data + t->offsets[1], t->width, t->height, t->rowPitch[1], t->formats[0]);
		sub_141DEBAB0(&t->views[2], data + t->offsets[2], t->width, t->height, t->rowPitch[2], t->formats[1]);
		break;
	}
	case STREAM_IMAGE:
		Remake(images[0]);
		break;
	}
}

// 141E05800  gfx_d3d/r_stream_wrapper.cpp
// An asset's data is leaving. The three textures' pointers stay as they were (B0123).
void sub_141E05800(unsigned char kind, void *asset)
{
	GfxImage *const *images = (GfxImage *const *)asset;
	switch (kind)
	{
	case STREAM_CUBES:
		sub_141D6F310((const GfxStreamedCubes *)asset, 0);
		break;
	case STREAM_IMAGES:
		DropTexture(images[0]);
		DropTexture(images[1]);
		DropTexture(images[2]);
		break;
	case STREAM_BUFFER:
	{
		GfxStreamedBuffer *streamed = (GfxStreamedBuffer *)asset;
		sub_141D7EBE0(&streamed->buffer);
		sub_141D7EBE0((GfxBuffer *)(streamed->shared + 0x10));
		break;
	}
	case STREAM_TEXTURES:
	{
		void *const *views = ((const GfxStreamedTextures *)asset)->views;
		ReleaseTexture(views[0]);
		ReleaseTexture(views[1]);
		ReleaseTexture(views[2]);
		break;
	}
	case STREAM_IMAGE:
		Remake(images[0]);
		break;
	}
}

static void ReleaseBuffer(void **buffer)
{
	if (*buffer)
	{
		sub_141DD3730(*buffer, MEMORY_INDEX_BUFFERS);
		if (*buffer)
			ComCall<unsigned long>(*buffer, UNK_Release);
		*buffer = nullptr;
	}
}

// 141D6EEF0  gfx_d3d (file unknown)
// Lets go of a streamed mesh's buffers.
void sub_141D6EEF0(GfxStreamedMesh *mesh)
{
	if (!mesh->data || !(mesh->data->flags & MESH_STREAMED))
		return;
	if (mesh->data->flags & MESH_HAS_BUFFERS)
	{
		ReleaseBuffer(&mesh->data->buffers[3]);
		if (!(mesh->data->flags & MESH_SHARED_BUFFER))
			ReleaseBuffer(&mesh->data->buffers[2]);
		ReleaseBuffer(&mesh->data->buffers[0]);
		ReleaseBuffer(&mesh->data->buffers[1]);
	}
	mesh->data->flags &= ~MESH_HAS_BUFFERS;
	mesh->data->flags &= ~MESH_LOADING;
}
