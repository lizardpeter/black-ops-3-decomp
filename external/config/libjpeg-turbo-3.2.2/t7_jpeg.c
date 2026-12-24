/* The game's two uses of JPEG (enhanced/gfx_d3d/jpeg.cpp) on libjpeg-turbo 3.2.2. This repo's own. Nothing here reads or writes past what it was given: every error of the library, a picture
   that doesn't fit included, ends in setjmp's second return. */
#include <setjmp.h>
#include <stddef.h>
#include <string.h>
#include "jinclude.h"
#include "jpeglib.h"
#include "jerror.h"

typedef struct {
    struct jpeg_error_mgr library;  /* first: the library only knows this part */
    jmp_buf stop;
} Errors;

static void on_error(j_common_ptr jpeg)
{
    longjmp(((Errors *)jpeg->err)->stop, 1);
}

static void on_message(j_common_ptr jpeg, int level) {}
static void no_output(j_common_ptr jpeg) {}

static struct jpeg_error_mgr *errors(Errors *e)
{
    jpeg_std_error(&e->library);
    e->library.error_exit = on_error;
    e->library.emit_message = on_message;
    e->library.output_message = no_output;
    return &e->library;
}

static void nothing(j_compress_ptr jpeg) {}

static boolean full(j_compress_ptr jpeg)
{
    ERREXIT1(jpeg, JERR_BUFFER_SIZE, 0);
    return FALSE;
}

/* a picture of blue, green, red bytes as the game's own settings make it (libjpeg's defaults at a quality); the size, 0 when it can't be made */
unsigned t7_jpeg_encode(const unsigned char *bgr, unsigned width, unsigned height, int quality, const char *comment,
                        unsigned char *out, unsigned size)
{
    struct jpeg_compress_struct jpeg;
    struct jpeg_destination_mgr to = {out, size, nothing, full, nothing};
    Errors e;
    memset(&jpeg, 0, sizeof jpeg);
    jpeg.err = errors(&e);
    if (setjmp(e.stop)) {
        jpeg_destroy_compress(&jpeg);
        return 0;
    }
    jpeg_create_compress(&jpeg);
    jpeg.dest = &to;
    jpeg.image_width = width;
    jpeg.image_height = height;
    jpeg.input_components = 3;
    jpeg.in_color_space = JCS_EXT_BGR;
    jpeg_set_defaults(&jpeg);
    jpeg_set_quality(&jpeg, quality, TRUE);
    jpeg_start_compress(&jpeg, TRUE);
    if (comment && *comment)
        jpeg_write_marker(&jpeg, JPEG_COM, (const JOCTET *)comment, (unsigned)strlen(comment) + 1);
    while (jpeg.next_scanline < jpeg.image_height) {
        JSAMPROW row = (JSAMPROW)bgr + (size_t)jpeg.next_scanline * width * 3;
        jpeg_write_scanlines(&jpeg, &row, 1);
    }
    jpeg_finish_compress(&jpeg);
    jpeg_destroy_compress(&jpeg);
    return size - (unsigned)to.free_in_buffer;
}

static void too_many_scans(j_common_ptr jpeg)
{
    /* a small file can ask for the whole picture to be gone over thousands of times */
    if (((j_decompress_ptr)jpeg)->input_scan_number > 100)
        ERREXIT(jpeg, JERR_CANT_SUSPEND);
}

static struct {
    struct jpeg_decompress_struct jpeg;
    struct jpeg_progress_mgr progress;
    Errors errors;
} s_picture; /* one at a time, as in the original */

void t7_jpeg_close(void)
{
    jpeg_destroy_decompress(&s_picture.jpeg);
}

/* starts a color picture of 8 bits a channel and gives its size; 0 when it can't be decoded */
int t7_jpeg_open(const unsigned char *data, unsigned length, int *width, int *height)
{
    struct jpeg_decompress_struct *jpeg = &s_picture.jpeg;
    memset(&s_picture, 0, sizeof s_picture);
    jpeg->err = errors(&s_picture.errors);
    if (setjmp(s_picture.errors.stop)) {
        t7_jpeg_close();
        return 0;
    }
    jpeg_create_decompress(jpeg);
    s_picture.progress.progress_monitor = too_many_scans;
    jpeg->progress = &s_picture.progress;
    jpeg_mem_src(jpeg, data, length);
    jpeg_read_header(jpeg, TRUE);
    if (jpeg->num_components != 3 || jpeg->data_precision != 8)
        ERREXIT(jpeg, JERR_CONVERSION_NOTIMPL);
    jpeg->out_color_space = JCS_EXT_RGBA;
    jpeg_start_decompress(jpeg);
    *width = jpeg->output_width;
    *height = jpeg->output_height;
    return 1;
}

/* the first rows of the open picture as red, green, blue, 255, and closes it; 0 when that isn't all of them */
int t7_jpeg_read(unsigned char *out, int row_pitch, unsigned rows)
{
    struct jpeg_decompress_struct *jpeg = &s_picture.jpeg;
    if (setjmp(s_picture.errors.stop)) {
        t7_jpeg_close();
        return 0;
    }
    while (jpeg->output_scanline < jpeg->output_height && jpeg->output_scanline != rows) {
        JSAMPROW row = out + (ptrdiff_t)jpeg->output_scanline * row_pitch;
        jpeg_read_scanlines(jpeg, &row, 1);
    }
    jpeg_finish_decompress(jpeg);
    t7_jpeg_close();
    return 1;
}
