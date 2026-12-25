// Converts shaders and runs them on the renderer's own Vulkan device, for tests/vulkan/test_convert.py.
//
//   run_converted <compute.dxbc> <constants> <output>
//
// b0: the words of <constants>. t0: a structured buffer of 16 words, i * 3 + 1. t1: a buffer of R32G32B32A32_UINT texels
// over the same words. t2, t3: nothing bound. u0: 256 words, written to <output>. u1: 64 words of 100 with a counter that
// starts at 5, written after them with the counter last.
//
//   run_converted <vertex.dxbc> <pixel.dxbc> <output> draw
//
// s0 is a point sampler that clamps, t4 (compute and pixel) a 2D array of floats: 16x8, 3 mip levels, 2 slices, each texel
// holding its own x, y, slice and level. s1 compares "less" and t5 is a depth texture, 0.25 at level 0 and 0.5 at level 1.
//
// Draws a quad over three 16x16 float targets, written to <output>: indexes 0-3 on top of base vertex 4. A vertex is a
// float4 at location 0 (clip position, w 2, depth 0.5), signed 16-bit pairs at 1 and unsigned 8-bit ones at 2.
#include <stdio.h>
#include <string.h>

#include "dxbc_convert.h"
#include "vk_platform.h"

static u32 s_file[1 << 18], s_constants[1 << 14];

static u32 ReadFile(const char *path, void *to, u32 size)
{
	FILE *in = fopen(path, "rb");
	if (!in)
		return 0;
	const u32 got = (u32)fread(to, 1, size, in);
	fclose(in);
	return got;
}

static GfxVkImage s_texture, s_depth;
static GfxVkBuffer s_texels;
static VkSampler s_sampler, s_comparison;

static bool MakeTexture()
{
	GfxVkImageParms parms = {};
	parms.format = VK_FORMAT_R32G32B32A32_SFLOAT;
	parms.width = 16;
	parms.height = 8;
	parms.depth = 1;
	parms.mipLevels = 3;
	parms.arrayLayers = 2;
	parms.samples = VK_SAMPLE_COUNT_1_BIT;
	parms.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	VkSamplerCreateInfo sampler = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
	sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	sampler.maxLod = VK_LOD_CLAMP_NONE;
	s_sampler = GfxVkSampler_Create(&sampler);
	sampler.compareEnable = VK_TRUE;
	sampler.compareOp = VK_COMPARE_OP_LESS;
	s_comparison = GfxVkSampler_Create(&sampler);
	GfxVkImageParms depth = parms;
	depth.format = VK_FORMAT_D32_SFLOAT;
	depth.width = depth.height = 4;
	depth.mipLevels = 2;
	depth.arrayLayers = 1;
	return s_sampler && s_comparison && GfxVkImage_Create(&s_depth, &depth) && GfxVkImage_Create(&s_texture, &parms) && GfxVkBuffer_Create(&s_texels, 16 * 8 * 2 * 2 * 16 + 80, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, GFXVK_MEMORY_SHARED);
}

static void FillTexture(VkCommandBuffer cmd)
{
	VkBufferImageCopy copies[3] = {};
	float *texel = (float *)s_texels.allocation.mapped;
	for (u32 level = 0; level < 3; level++)
	{
		copies[level].bufferOffset = (u64)((u8 *)texel - (u8 *)s_texels.allocation.mapped);
		copies[level].imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 2};
		copies[level].imageExtent = {16u >> level, 8u >> level, 1};
		for (u32 slice = 0; slice < 2; slice++)
			for (u32 y = 0; y < 8u >> level; y++)
				for (u32 x = 0; x < 16u >> level; x++, texel += 4)
					texel[0] = (float)x, texel[1] = (float)y, texel[2] = (float)slice, texel[3] = (float)level;
	}
	GfxVkImage_Transition(cmd, &s_texture, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	vk.CmdCopyBufferToImage(cmd, s_texels.buffer, s_texture.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 3, copies);
	for (u32 level = 0; level < 2; level++)
	{
		copies[level].bufferOffset = (u64)((u8 *)texel - (u8 *)s_texels.allocation.mapped);
		copies[level].imageSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, level, 0, 1};
		copies[level].imageExtent = {4u >> level, 4u >> level, 1};
		for (u32 i = 0; i < 16u >> 2 * level; i++)
			*texel++ = 0.25f * (float)(level + 1);
	}
	GfxVkImage_Transition(cmd, &s_depth, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	vk.CmdCopyBufferToImage(cmd, s_texels.buffer, s_depth.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 2, copies);
}

static void FreeTexture()
{
	GfxVkImage_Destroy(&s_texture);
	GfxVkImage_Destroy(&s_depth);
	GfxVkBuffer_Destroy(&s_texels);
	vk.DestroySampler(gfxVk.device, s_sampler, nullptr);
	vk.DestroySampler(gfxVk.device, s_comparison, nullptr);
}

static GfxVkShader *Shader(const char *path)
{
	const u32 size = ReadFile(path, s_file, sizeof(s_file));
	DxbcShader shader;
	if (!Dxbc_Convert(s_file, size, &shader))
	{
		printf("not converted: %s (%u)\n", shader.error, shader.errorDetail);
		return nullptr;
	}
	GfxVkShader *made = GfxVkShader_Create(shader.stage, shader.spirv, shader.wordCount, shader.bindings, shader.bindingCount, 0);
	GfxVkPlatform_Free(shader.spirv);
	return made;
}

struct Vertex
{
	float position[4];
	short pair[2];
	u8 bytes[4];
};

static int DrawQuad(const char *vertexPath, const char *pixelPath, const char *outputPath)
{
	GfxVkInitParms parms = {};
	parms.validation = true;
	if (!GfxVk_Init(&parms))
	{
		printf("%s\n", gfxVk.error);
		return 1;
	}
	GfxVkShader *vs = Shader(vertexPath), *ps = Shader(pixelPath);
	GfxVkImage targets[3];
	GfxVkBuffer readback;
	GfxVkImageParms image = {};
	image.format = VK_FORMAT_R32G32B32A32_SFLOAT;
	image.width = image.height = 16;
	image.depth = image.mipLevels = image.arrayLayers = 1;
	image.samples = VK_SAMPLE_COUNT_1_BIT;
	image.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	bool made = vs && ps && MakeTexture() && GfxVkBuffer_Create(&readback, 4096, VK_BUFFER_USAGE_TRANSFER_DST_BIT, GFXVK_MEMORY_SHARED);
	for (GfxVkImage &target : targets)
		made = made && GfxVkImage_Create(&target, &image);
	if (!made)
	{
		printf("%s\n", gfxVk.error);
		return 1;
	}
	GfxVkVertexLayout layout = {};
	layout.attributeCount = 3;
	layout.attributes[0] = {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0};
	layout.attributes[1] = {1, 0, VK_FORMAT_R16G16_SINT, 16};
	layout.attributes[2] = {2, 0, VK_FORMAT_R8G8B8A8_UINT, 20};
	layout.streamCount = 1;
	layout.streamRate[0] = VK_VERTEX_INPUT_RATE_VERTEX;
	GfxVkBlendState blend = {};
	for (VkPipelineColorBlendAttachmentState &target : blend.targets)
		target.colorWriteMask = 0xF;
	GfxVkDepthStencilState depth = {};
	depth.depthCompare = VK_COMPARE_OP_ALWAYS;
	GfxVkRasterizerState raster = {};
	raster.polygonMode = VK_POLYGON_MODE_FILL;
	raster.cullMode = VK_CULL_MODE_BACK_BIT;
	raster.depthClip = true;

	FILE *out = fopen(outputPath, "wb");
	if (!out)
		return 1;
	const int full[4] = {0, 0, 16, 16};
	GfxVkImage *bound[3] = {&targets[0], &targets[1], &targets[2]};
	for (u32 target = 0; target < 3; target++)
	{
		GfxDevice device;
		VkCommandBuffer cmd = GfxVk_BeginFrame();
		FillTexture(cmd);
		device.Begin(cmd);
		device.SetSampler(GFXVK_PS, 0, s_sampler);
		device.SetTexture(GFXVK_PS, 4, &s_texture, VK_NULL_HANDLE);
		GfxVkUpload vertices, indexes;
		if (!GfxVkUpload_Alloc(sizeof(Vertex) * 8, 4, &vertices) || !GfxVkUpload_Alloc(8, 2, &indexes))
			return 1;
		memset(vertices.data, 0, sizeof(Vertex) * 8);
		for (u32 i = 0; i < 4; i++)
		{
			// clockwise on the screen as a strip: top left, top right, bottom left, bottom right
			Vertex &v = ((Vertex *)vertices.data)[4 + i];
			v = {{i & 1 ? 2.0f : -2.0f, i & 2 ? -2.0f : 2.0f, 1, 2}, {(short)(-300 - (int)i), 7}, {200, (u8)i, 0, 0}};
			((u16 *)indexes.data)[i] = (u16)i;
		}
		device.SetRenderTargets(3, bound, nullptr);
		device.SetViewport(full, 0, 1);
		device.SetScissor(full);
		device.SetRenderStates(GfxVkBlendState_Create(&blend), GfxVkDepthStencilState_Create(&depth),
			GfxVkRasterizerState_Create(&raster), 0);
		device.SetShader(GFXVK_VS, vs);
		device.SetShader(GFXVK_PS, ps);
		device.SetVertexLayout(GfxVkVertexLayout_Create(&layout));
		device.SetTopology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP);
		device.SetVertexBuffer(0, vertices.buffer, vertices.offset, sizeof(Vertex));
		device.SetIndexBuffer(indexes.buffer, indexes.offset, VK_INDEX_TYPE_UINT16);
		const bool drew = device.DrawIndexed(4, 1, 0, 4, 0);
		device.CopyImageToBuffer(&targets[target], &readback);
		device.End();
		if (!GfxVk_EndFrame() || !drew)
		{
			printf("%s\n", gfxVk.error);
			return 1;
		}
		vk.DeviceWaitIdle(gfxVk.device);
		fwrite(readback.allocation.mapped, 1, 4096, out);
	}
	fclose(out);
	FreeTexture();
	for (GfxVkImage &target : targets)
		GfxVkImage_Destroy(&target);
	GfxVkBuffer_Destroy(&readback);
	GfxVkShader_Destroy(vs);
	GfxVkShader_Destroy(ps);
	GfxVkPipelines_Shutdown();
	GfxVk_Shutdown();
	return 0;
}

int main(int argc, char **argv)
{
	if (argc == 5)
		return DrawQuad(argv[1], argv[2], argv[3]);
	if (argc != 4)
		return 2;
	const u32 size = ReadFile(argv[1], s_file, sizeof(s_file)), constants = ReadFile(argv[2], s_constants, sizeof(s_constants));
	DxbcShader shader;
	if (!Dxbc_Convert(s_file, size, &shader))
	{
		printf("not converted: %s (%u)\n", shader.error, shader.errorDetail);
		return 1;
	}
	GfxVkInitParms parms = {};
	parms.validation = true;
	if (!GfxVk_Init(&parms))
	{
		printf("%s\n", gfxVk.error);
		return 1;
	}
	GfxVkShader *cs = GfxVkShader_Create(shader.stage, shader.spirv, shader.wordCount, shader.bindings, shader.bindingCount, 0);
	GfxVkBuffer input, output, second, counter;
	const VkBufferUsageFlags usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT;
	if (!cs || !MakeTexture() || !GfxVkBuffer_Create(&input, 64, usage, GFXVK_MEMORY_SHARED) || !GfxVkBuffer_Create(&output, 1024, usage, GFXVK_MEMORY_SHARED) ||
		!GfxVkBuffer_Create(&second, 256, usage, GFXVK_MEMORY_SHARED) || !GfxVkBuffer_Create(&counter, 4, usage, GFXVK_MEMORY_SHARED))
	{
		printf("%s\n", gfxVk.error);
		return 1;
	}
	for (u32 i = 0; i < 16; i++)
		((u32 *)input.allocation.mapped)[i] = i * 3 + 1;
	memset(output.allocation.mapped, 0xEE, 1024);
	for (u32 i = 0; i < 64; i++)
		((u32 *)second.allocation.mapped)[i] = 100;
	*(u32 *)counter.allocation.mapped = 5;
	const VkBufferView texels = GfxVkBuffer_CreateView(&input, VK_FORMAT_R32G32B32A32_UINT, 0, 0);

	GfxDevice device;
	VkCommandBuffer cmd = GfxVk_BeginFrame();
	FillTexture(cmd);
	device.Begin(cmd);
	device.SetSampler(GFXVK_CS, 0, s_sampler);
	device.SetTexture(GFXVK_CS, 4, &s_texture, VK_NULL_HANDLE);
	device.SetSampler(GFXVK_CS, 1, s_comparison);
	device.SetTexture(GFXVK_CS, 5, &s_depth, VK_NULL_HANDLE);
	device.SetShader(GFXVK_CS, cs);
	device.UploadConstants(0, s_constants, constants);
	device.SetBuffer(GFXVK_CS, 0, &input, 0, 0);
	device.SetTypedBuffer(GFXVK_CS, 1, texels);
	device.SetUnorderedBuffer(GFXVK_CS, 0, &output, 0, 0);
	device.SetUnorderedBuffer(GFXVK_CS, 1, &second, 0, 0);
	device.SetUnorderedCounter(GFXVK_CS, 1, &counter);
	const bool ran = device.Dispatch(1, 1, 1);
	device.End();
	if (!ran || !GfxVk_EndFrame())
	{
		printf("%s\n", gfxVk.error);
		return 1;
	}
	vk.DeviceWaitIdle(gfxVk.device);
	FILE *out = fopen(argv[3], "wb");
	if (!out)
		return 1;
	fwrite(output.allocation.mapped, 1, 1024, out);
	fwrite(second.allocation.mapped, 1, 256, out);
	fwrite(counter.allocation.mapped, 1, 4, out);
	fclose(out);
	FreeTexture();
	vk.DestroyBufferView(gfxVk.device, texels, nullptr);
	GfxVkBuffer_Destroy(&input);
	GfxVkBuffer_Destroy(&output);
	GfxVkBuffer_Destroy(&second);
	GfxVkBuffer_Destroy(&counter);
	GfxVkShader_Destroy(cs);
	GfxVkPlatform_Free(shader.spirv);
	GfxVkPipelines_Shutdown();
	GfxVk_Shutdown();
	return 0;
}
