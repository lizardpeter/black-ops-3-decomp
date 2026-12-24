// The game's JPEG, enhanced (P0098, B0148): libjpeg-turbo 3.2.2 instead of the exe's libjpeg 6b from 1998.
//
// Four functions have the library's calls inlined, so they are replaced whole: the one that writes a screenshot or a
// paint job's picture, and the three that decode a thumbnail (R_StreamThumbnail). The settings are the same, and so is
// every byte of the pictures written.
#include <stdlib.h>

#include "qcommon/common.h"
#include "qcommon/files.h"

extern char r_screenshotDir[];  // 15465F830 (name made up): the folder screenshots go to; empty for fs_gamedir
extern char fs_gamedir[];       // 1490FFFD0
bool FS_Delete(const char *name);

// external/config/libjpeg-turbo-3.2.2/t7_jpeg.c
extern "C" {
unsigned int t7_jpeg_encode(const unsigned char *bgr, unsigned int width, unsigned int height, int quality,
	const char *comment, unsigned char *out, unsigned int size);  // the size, 0 when it can't be made
int t7_jpeg_open(const unsigned char *data, unsigned int length, int *width, int *height);
int t7_jpeg_read(unsigned char *out, int rowPitch, unsigned int rows);
void t7_jpeg_close();
}

// 141DADCB0 (name made up). bgr is width * height pixels of blue, green and red, top row first. The JPEG goes to buffer,
// which has room for width * height * 3 bytes, or to the file name; size, when given, gets how long it is. When there is
// no JPEG (out of memory, or a picture too small for one to fit) the size is 0 and no file is written; the original
// stopped at nothing and wrote on past its buffer.
void R_SaveJpeg(const char *name, int, int width, int height, unsigned char *bgr, unsigned char *buffer, int *size,
	const char *comment)
{
	const unsigned int room = static_cast<unsigned int>(width) * height * 3;
	unsigned char *const jpeg = buffer != nullptr ? buffer : static_cast<unsigned char *>(malloc(room));
	const int length = jpeg == nullptr ? 0
		: static_cast<int>(t7_jpeg_encode(bgr, width, height, 90, comment, jpeg, room));
	if (name != nullptr && length > 0) {
		FILE *const file = FS_FOpenFileWriteToDir(name, r_screenshotDir[0] != '\0' ? r_screenshotDir : fs_gamedir);
		if (file == nullptr) {
			Com_PrintWarning(8, 0, "Failed to open %s\n", name);
		} else {
			const size_t written = fwrite(jpeg, 1, length, file);
			fclose(file);
			if (written != static_cast<size_t>(length))
				FS_Delete(name);
		}
	}
	if (size != nullptr)
		*size = length;
	if (buffer == nullptr)
		free(jpeg);
}

// 141DAE450
void *sub_141DAE450(const char *data, int size, int *width, int *height, int *format)
{
	static char s_open;
	const unsigned char *const bytes = reinterpret_cast<const unsigned char *>(data);
	if (size < 2 || bytes[0] != 0xFF || bytes[1] != 0xD8 || !t7_jpeg_open(bytes, size, width, height))
		return nullptr;
	*format = 28;  // DXGI_FORMAT_R8G8B8A8_UNORM
	return &s_open;  // whoever opens it only hands this back
}

// 141DAE720
bool sub_141DAE720(void *, unsigned char *out, int rowPitch, unsigned int rows)
{
	return t7_jpeg_read(out, rowPitch, rows) != 0;
}

// 141DAE8F0
bool sub_141DAE8F0(void *)
{
	t7_jpeg_close();
	return true;
}
