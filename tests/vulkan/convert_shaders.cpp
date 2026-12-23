// Converts every shader in a folder with the enhanced build's converter (enhanced/gfx_vk/dxbc_convert.cpp).
//
//   convert_shaders <in> <out> <list>     list: a file with one name per line; reads <in>/<name>.dxbc, writes
//                                         <out>/<name>.spv; prints a line for each that fails
//   convert_shaders <in> - <list>         writes nothing; prints the converter's version and a sum over all that comes out
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dxbc_convert.h"
#include "spirv_pack.h"
#include "vk_platform.h"

int main(int argc, char **argv)
{
	if (argc != 4)
		return 2;
	FILE *list = fopen(argv[3], "r");
	if (!list)
		return 2;
	char name[256], path[1024];
	unsigned int done = 0, failed = 0;
	unsigned long long words = 0, sum = 0;
	const bool write = strcmp(argv[2], "-") != 0;
	while (fgets(name, sizeof(name), list))
	{
		name[strcspn(name, "\r\n")] = 0;
		snprintf(path, sizeof(path), "%s/%s.dxbc", argv[1], name);
		FILE *in = fopen(path, "rb");
		if (!in)
		{
			printf("FAIL %s: not there\n", name);
			failed++;
			continue;
		}
		fseek(in, 0, SEEK_END);
		const long size = ftell(in);
		fseek(in, 0, SEEK_SET);
		void *data = malloc(size);
		const bool read = fread(data, 1, size, in) == (size_t)size;
		fclose(in);
		DxbcShader shader;
		if (!read || !Dxbc_Convert(data, (u32)size, &shader))
		{
			printf("FAIL %s: %s (%u)\n", name, read ? shader.error : "can't read", read ? shader.errorDetail : 0);
			failed++;
		}
		else
		{
			snprintf(path, sizeof(path), "%s/%s.spv", argv[2], name);
			FILE *out = write ? fopen(path, "wb") : nullptr;
			if (write && (!out || fwrite(shader.spirv, 4, shader.wordCount, out) != shader.wordCount))
			{
				printf("FAIL %s: can't write\n", name);
				failed++;
			}
			if (out)
				fclose(out);
			// the same from an odd address: in a fastfile's memory a shader starts at any byte
			unsigned char *moved = (unsigned char *)malloc(size + 1);
			memcpy(moved + 1, data, size);
			DxbcShader again;
			if (!Dxbc_Convert(moved + 1, (u32)size, &again))
			{
				printf("FAIL %s: from an odd address: %s (%u)\n", name, again.error, again.errorDetail);
				failed++;
			}
			else
			{
				if (again.wordCount != shader.wordCount || memcmp(again.spirv, shader.spirv, shader.wordCount * 4ull))
				{
					printf("FAIL %s: another result from an odd address\n", name);
					failed++;
				}
				GfxVkPlatform_Free(again.spirv);
			}
			free(moved);
			words += shader.wordCount;
			const unsigned int about[] = {shader.stage, shader.wordCount, shader.bindingCount, shader.inputs, shader.integerInputs,
				shader.outputs, shader.integerOutputs};
			sum = Spirv_Checksum(about, sizeof(about), sum);
			sum = Spirv_Checksum(shader.bindings, shader.bindingCount * sizeof(shader.bindings[0]), sum);
			sum = Spirv_Checksum(shader.spirv, shader.wordCount * 4ull, sum);
			done++;
			GfxVkPlatform_Free(shader.spirv);
		}
		free(data);
	}
	fclose(list);
	printf("%u converted, %u failed, %llu words\n", done, failed, words);
	if (!write)
		printf("version %d sum %016llx\n", DXBC_CONVERTER_VERSION, sum);
	return failed ? 1 : 0;
}
