/* Pictures of every kind written and read back in every way the library has, whole, cut and damaged. The functions of its
 * interface that the game's own took in (jpeg_create_compress, jpeg_write_scanlines, ...) are done here as they do it. */
#define JPEG_INTERNALS
#include "jinclude.h"
#include "jpeglib.h"
#include "jerror.h"
#include "work.h"
#include <setjmp.h>
extern void *malloc(size_t);
extern void free(void *);
static jmp_buf s_back;
extern void emit_message(j_common_ptr, int), format_message(j_common_ptr, char *), reset_error_mgr(j_common_ptr);
static u8 picture[200 * 200 * 4], file[400000], saved[400000];
static u32 file_size;
static struct jpeg_destination_mgr s_to;
static struct jpeg_source_mgr s_from;
static int s_piece, s_small;

static void Exit(void) {}
static void Print(const char *text) {}
static void Failed(j_common_ptr c) { char text[JMSG_LENGTH_MAX]; c->err->format_message(c, text); longjmp(s_back, 1); }
static void Message(j_common_ptr c) { char text[JMSG_LENGTH_MAX]; c->err->format_message(c, text); }
static void Start(j_compress_ptr c) {}
static void Restart(j_decompress_ptr c) {}
static boolean Full(j_compress_ptr c)
{
	file_size += s_piece;
	if (s_small == 2 && Random(300) == 0)
		return 0; /* which most of the library can't have */
	s_piece = s_small ? 1 + Random(3) : 1 + Random(1000);
	if (file_size + 1000 > sizeof file)
		longjmp(s_back, 1);
	s_to.next_output_byte = file + file_size, s_to.free_in_buffer = s_piece;
	return 1;
}
static void End(j_compress_ptr c) { file_size += s_piece - s_to.free_in_buffer; }
static u32 s_at;
static boolean More(j_decompress_ptr c)
{
	static const u8 end[] = {0xFF, JPEG_EOI};
	u32 n = Random(8) ? 1 + Random(3000) : 1 + Random(4);
	if (s_at >= file_size) {
		s_from.next_input_byte = end, s_from.bytes_in_buffer = 2;
		return 1;
	}
	if (Random(9) == 0)
		return 0; /* nothing yet */
	if (n > file_size - s_at)
		n = file_size - s_at;
	s_from.next_input_byte = file + s_at, s_from.bytes_in_buffer = n, s_at += n;
	return 1;
}
static void Skip(j_decompress_ptr c, long n)
{
	while (n > 0) {
		if ((long)s_from.bytes_in_buffer > n) { s_from.next_input_byte += n, s_from.bytes_in_buffer -= n; return; }
		n -= s_from.bytes_in_buffer, s_from.bytes_in_buffer = 0;
		if (s_at >= file_size) return;
		while (!More(c))
			;
	}
}
static void Nothing(j_decompress_ptr c) {}
static void Errors(struct jpeg_error_mgr *e, int i)
{
	jpeg_std_error(e);
	/* the exe's own, whose names are static in the library */
	e->error_exit = Failed, e->output_message = Message, e->emit_message = emit_message, e->format_message = format_message, e->reset_error_mgr = reset_error_mgr;
	if (i % 90 == 1) { /* what ends a program that gives nothing else */
		struct jpeg_compress_struct c;
		extern void error_exit(j_common_ptr), output_message(j_common_ptr);
		memset(&c, 0, sizeof c), c.err = e, e->exit_program = Exit, e->print = Print, e->output_message = output_message, e->msg_code = i % 124, e->msg_parm.i[0] = 5;
		error_exit((j_common_ptr)&c), output_message((j_common_ptr)&c), e->output_message = Message;
		format_message((j_common_ptr)&c, (char *)picture), e->msg_code = 500, format_message((j_common_ptr)&c, (char *)picture), e->msg_code = 0;
	}
	e->trace_level = i % 5 == 0 ? 3 : 0, e->exit_program = Exit, e->print = Print;
}

static void Paint(int w, int h, int planes, int kind)
{
	int x, y, k;
	for (y = 0; y < h; y++)
		for (x = 0; x < w; x++)
			for (k = 0; k < planes; k++) {
				u8 *p = picture + (y * w + x) * planes + k;
				*p = kind == 0 ? x * 5 + y * (k + 1) : kind == 1 ? Random(256) : kind == 2 ? (x / 9 + y / 7 & 1 ? 255 : 20 * k) : kind == 3 ? 77 : (x + k * 40) * 2;
			}
}
static int Compress(int i, int w, int h)
{
	static const int inputs[] = {JCS_RGB, JCS_RGB, JCS_GRAYSCALE, JCS_CMYK, JCS_YCbCr, JCS_RGB, JCS_UNKNOWN, JCS_YCCK};
	struct jpeg_compress_struct c;
	struct jpeg_error_mgr e;
	int in = inputs[i % 8], planes = in == JCS_GRAYSCALE ? 1 : in == JCS_CMYK || in == JCS_YCCK ? 4 : in == JCS_UNKNOWN ? 2 : 3, k;
	unsigned table[64];
	Paint(w, h, planes, i % 5);
	memset(&c, 0, sizeof c);
	Errors(&e, i), c.err = &e;
	file_size = 0;
	if (setjmp(s_back)) {
		if (c.mem) c.mem->self_destruct((j_common_ptr)&c);
		return 0;
	}
	jinit_memory_mgr((j_common_ptr)&c), c.mem->get = malloc, c.mem->release = free;
	c.input_gamma = 1.0, c.global_state = 100;
	s_small = i % 6 == 1 ? 1 : i % 12 == 4 ? 2 : 0, s_piece = s_small ? 2 : 700, s_to.next_output_byte = file, s_to.free_in_buffer = s_piece, s_to.init_destination = Start, s_to.empty_output_buffer = Full, s_to.term_destination = End, c.dest = &s_to;
	c.image_width = w, c.image_height = h, c.input_components = planes, c.in_color_space = in;
	jpeg_set_defaults(&c);
	for (k = 0; k < 64; k++)
		table[k] = i % 6 == 0 ? 1 : 1 + k * (i % 7 + 1) / 3 + (i % 41 == 0) * 300;
	for (k = 0; k < 2; k++)
		jpeg_add_quant_table(&c, k, table, 60 + i % 90, i % 41 != 0);
	switch (i % 11) {
	case 1: if (in == JCS_RGB) jpeg_set_colorspace(&c, JCS_GRAYSCALE); break;
	case 2: if (in == JCS_RGB) jpeg_set_colorspace(&c, JCS_RGB); break;
	case 3: if (in == JCS_CMYK) jpeg_set_colorspace(&c, JCS_YCCK); break;
	case 4: if (in == JCS_YCbCr) jpeg_set_colorspace(&c, JCS_GRAYSCALE); break;
	}
	if (c.num_components > 1)
		c.comp_info[0].h_samp_factor = 1 + i / 8 % 2 + (i % 37 == 5), c.comp_info[0].v_samp_factor = 1 + i / 16 % 2 + (i % 37 == 6) * 2;
	if (i % 13 == 7 && c.num_components == 3)
		c.comp_info[0].h_samp_factor = 4, c.comp_info[0].v_samp_factor = 1;
	c.dct_method = i / 3 % 3, c.smoothing_factor = i % 4 == 3 ? 40 : 0, c.optimize_coding = i % 5 == 2;
	c.restart_interval = i % 7 == 3 ? 3 : 0, c.restart_in_rows = i % 9 == 4;
	c.write_JFIF_header = i % 19 != 3 && c.write_JFIF_header;
	if (i % 3 == 1)
		jpeg_simple_progression(&c);
	else if (i % 10 == 2 && c.num_components == 3) { /* each component on its own */
		static jpeg_scan_info scans[3];
		for (k = 0; k < 3; k++)
			scans[k].comps_in_scan = 1, scans[k].component_index[0] = k, scans[k].Ss = 0, scans[k].Se = 63, scans[k].Ah = scans[k].Al = 0;
		if (i % 70 == 2) scans[1].component_index[0] = 0;
		c.scan_info = scans, c.num_scans = 3;
	}
	/* jpeg_start_compress */
	jpeg_suppress_tables(&c, 0);
	if (i % 6 == 5) c.err->reset_error_mgr((j_common_ptr)&c), s_to.init_destination(&c), jinit_marker_writer(&c), c.marker->write_tables_only(&c);
	jpeg_suppress_tables(&c, 0);
	c.err->reset_error_mgr((j_common_ptr)&c), s_to.init_destination(&c);
	jinit_compress_master(&c), c.master->prepare_for_pass(&c), c.next_scanline = 0, c.global_state = c.raw_data_in ? 102 : 101;
	c.marker->write_marker_header(&c, JPEG_COM, 5);
	for (k = 0; k < 5; k++) c.marker->write_marker_byte(&c, 'a' + k);
	while (c.next_scanline < c.image_height) { /* jpeg_write_scanlines */
		JSAMPROW rows[3];
		JDIMENSION done = 0, n = 1 + Random(3);
		for (k = 0; k < 3; k++) rows[k] = picture + (c.next_scanline + k < h ? c.next_scanline + k : h - 1) * w * planes;
		if (c.master->call_pass_startup) c.master->pass_startup(&c);
		if (n > c.image_height - c.next_scanline) n = c.image_height - c.next_scanline;
		c.main->process_data(&c, rows, &done, n), c.next_scanline += done;
	}
	c.master->finish_pass(&c); /* jpeg_finish_compress */
	while (!c.master->is_last_pass) {
		c.master->prepare_for_pass(&c);
		for (k = 0; k < c.total_iMCU_rows; k++)
			c.coef->compress_data(&c, (JSAMPIMAGE)NULL);
		c.master->finish_pass(&c);
	}
	c.marker->write_file_trailer(&c), s_to.term_destination(&c);
	c.mem->free_pool((j_common_ptr)&c, JPOOL_IMAGE), c.mem->self_destruct((j_common_ptr)&c);
	return 1;
}
static u32 s_sum;
static void Decompress(int i)
{
	struct jpeg_decompress_struct c;
	struct jpeg_error_mgr e;
	static u8 rows_data[8][200 * 4 + 64];
	JSAMPROW rows[8];
	int k, state, tries = 0, passes = 0;
	memset(&c, 0, sizeof c);
	Errors(&e, i), c.err = &e, s_at = 0;
	if (setjmp(s_back)) {
		if (c.mem) c.mem->self_destruct((j_common_ptr)&c);
		return;
	}
	jpeg_CreateDecompress(&c, JPEG_LIB_VERSION, sizeof c), c.mem->get = malloc, c.mem->release = free;
	memset(&s_from, 0, sizeof s_from), s_from.init_source = Nothing, s_from.fill_input_buffer = More, s_from.skip_input_data = Skip, s_from.resync_to_restart = jpeg_resync_to_restart, s_from.term_source = Nothing, c.src = &s_from;
	if (i % 4 == 1)
		c.mem->max_memory_to_use = 1000;
	while ((state = jpeg_read_header(&c, 1)) != JPEG_HEADER_OK)
		if (++tries > 20000) longjmp(s_back, 1);
	for (k = 0; k < 8; k++) rows[k] = rows_data[k];
	c.scale_denom = i % 3 ? 1 : 1 << i / 3 % 4, c.dct_method = i / 5 % 3, c.do_fancy_upsampling = i % 7 % 2, c.do_block_smoothing = i % 9 != 1;
	if (i % 6 == 2 && c.jpeg_color_space == JCS_YCbCr) c.out_color_space = i % 4 == 0 ? JCS_GRAYSCALE : JCS_YCbCr;
	if (i % 6 == 4 && c.jpeg_color_space == JCS_GRAYSCALE) c.out_color_space = JCS_RGB;
	if (i % 23 == 9) c.out_color_space = JCS_YCCK;
	if (i % 8 > 4) {
		c.quantize_colors = 1, c.two_pass_quantize = i % 16 > 7, c.dither_mode = i / 16 % 3, c.desired_number_of_colors = i % 5 == 0 ? 256 : 8 + i % 60;
		if (i % 29 == 3) c.desired_number_of_colors = 5;
	}
	c.buffered_image = i % 10 == 7;
	tries = 0;
	while (!jpeg_start_decompress(&c))
		if (++tries > 20000) longjmp(s_back, 1);
	if (c.output_width * c.output_components > sizeof rows_data[0]) longjmp(s_back, 1);
	if (c.buffered_image) {
		while (passes++ < 6) { /* jpeg_start_output and jpeg_finish_output are not in the exe; its parts are */
			while (!c.inputctl->eoi_reached && c.input_scan_number < passes)
				if (++tries > 20000 || c.inputctl->consume_input(&c) == JPEG_REACHED_EOI) break;
			c.output_scan_number = passes < c.input_scan_number ? passes : c.input_scan_number;
			c.master->prepare_for_output_pass(&c), c.output_scanline = 0, c.global_state = 205;
			while (c.master->is_dummy_pass) {
				while (c.output_scanline < c.output_height && ++tries < 40000) { JDIMENSION n = 0; c.main->process_data(&c, (JSAMPARRAY)NULL, &c.output_scanline, 0); }
				c.master->finish_output_pass(&c), c.master->prepare_for_output_pass(&c), c.output_scanline = 0;
			}
			while (c.output_scanline < c.output_height && ++tries < 40000)
				jpeg_read_scanlines(&c, rows, 1 + Random(8));
			c.master->finish_output_pass(&c);
			if (c.inputctl->eoi_reached || tries > 30000) break;
		}
		longjmp(s_back, 1);
	}
	while (c.output_scanline < c.output_height) {
		int n = jpeg_read_scanlines(&c, rows, 1 + Random(8));
		for (k = 0; k < n; k++) s_sum = s_sum * 31 + rows[k][Random(c.output_width)];
		if (++tries > 40000) longjmp(s_back, 1);
		if (c.output_scanline > 20 && i % 31 == 11) longjmp(s_back, 1);
	}
	if (i % 2) jpeg_read_scanlines(&c, rows, 1); /* one too many: a warning */
	while (!jpeg_finish_decompress(&c))
		if (++tries > 40000) longjmp(s_back, 1);
	c.mem->self_destruct((j_common_ptr)&c);
}
/* Everything that is refused: calls out of turn, and numbers out of range. */
static void Refused(int i)
{
	struct jpeg_compress_struct c;
	struct jpeg_decompress_struct d;
	struct jpeg_error_mgr e;
	unsigned table[64] = {0};
	JSAMPROW row = picture;
	Errors(&e, 1);
	memset(&c, 0, sizeof c), memset(&d, 0, sizeof d), c.err = d.err = &e;
	if (setjmp(s_back)) {
		if (c.mem) c.mem->self_destruct((j_common_ptr)&c);
		if (d.mem) d.mem->self_destruct((j_common_ptr)&d);
		return;
	}
	if (i % 13 == 12) FailAllocation(1 + i / 13);
	if (i % 13 < 7 || i % 13 == 12) {
		jinit_memory_mgr((j_common_ptr)&c), c.mem->get = malloc, c.mem->release = free, c.global_state = i % 13 == 6 ? 100 : 105;
		c.input_components = 3, c.in_color_space = i % 13 == 6 ? 9 : JCS_RGB, c.image_width = c.image_height = 8;
		switch (i % 13) {
		case 0: jpeg_set_defaults(&c); break;
		case 1: jpeg_add_quant_table(&c, 0, table, 100, 1); break;
		case 2: c.global_state = 100, jpeg_suppress_tables(&c, 0); break;
		case 3: c.global_state = 100, c.mem->alloc_small((j_common_ptr)&c, 5, 8); break;
		case 4: c.mem->alloc_large((j_common_ptr)&c, i & 1 ? 1 : -1, i & 1 ? 2000000000 : 8); break;
		case 5: i & 1 ? (void)c.mem->request_virt_sarray((j_common_ptr)&c, 0, 1, 8, 8, 8) : (void)c.mem->request_virt_barray((j_common_ptr)&c, 0, 1, 8, 8, 8); break;
		case 6: jpeg_set_defaults(&c); break;
		case 12: c.global_state = 100, jpeg_set_defaults(&c); break;
		}
		FailAllocation(0);
	} else {
		jpeg_CreateDecompress(&d, i % 13 == 7 ? 61 : JPEG_LIB_VERSION, i % 13 == 8 ? 5 : sizeof d);
		d.global_state = 200 + i / 13 % 12;
		d.src = &s_from, file_size = 0;
		switch (i % 13) {
		case 9: s_from.init_source = Nothing, jpeg_read_header(&d, 1); break;
		case 10: if (d.global_state < 202 || d.global_state > 204) jpeg_start_decompress(&d); break;
		case 11: jpeg_read_scanlines(&d, &row, 1); break;
		default: if (d.global_state < 205 || d.global_state == 209) jpeg_finish_decompress(&d);
		}
	}
	longjmp(s_back, 1);
}
__declspec(dllexport) int Work(void)
{
	static const int sizes[] = {64, 1, 17, 100, 33, 8, 150, 47};
	int i, k, n = 0;
	void *(**get)(size_t) = (void *)0x148CE40E0ull;
	void (**release)(void *) = (void *)0x148CE40E8ull;
	*get = malloc, *release = free;
	for (i = 0; i < 400; i++) {
		Processor(i), Refused(i);
		if (!Compress(i, sizes[i % 8], sizes[i / 8 % 8]))
			continue;
		n++;
		memcpy(saved, file, file_size);
		Decompress(i), Decompress(i * 7 + 3), Decompress(i * 5 + 1);
		for (k = 0; k < 2; k++) {
			file[k ? Random(file_size) : 2 + Random(file_size < 600 ? file_size - 2 : 600)] ^= 1 << Random(8);
			Decompress(i * 3 + k);
		}
		memcpy(file, saved, file_size);
		k = file_size, file_size = Random(k), Decompress(i + 2), file_size = k;
	}
	return n;
}
