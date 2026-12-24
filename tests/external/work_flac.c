#include "FLAC/stream_decoder.h"
#include "FLAC/stream_encoder.h"
#include "FLAC/metadata.h"
#include "protected/stream_decoder.h"
#include "work.h"
#include <string.h>
#define N 9000
static u8 file[500000];
static u32 size, at, piece;
static int pcm[N * 2];

static FLAC__StreamEncoderWriteStatus Made(const FLAC__StreamEncoder *e, const FLAC__byte *b, size_t n, unsigned samples, unsigned frame, void *c)
{
	if (at + n <= sizeof file)
		memcpy(file + at, b, n), at += n;
	if (size < at)
		size = at;
	return 0;
}
static FLAC__StreamEncoderSeekStatus Back(const FLAC__StreamEncoder *e, FLAC__uint64 to, void *c) { at = to; return 0; } /* to write the sound's sum */
static FLAC__StreamEncoderTellStatus Place(const FLAC__StreamEncoder *e, FLAC__uint64 *to, void *c) { *to = at; return 0; }
static FLAC__StreamDecoderReadStatus Read(const FLAC__StreamDecoder *d, FLAC__byte *b, size_t *n, void *c)
{
	u32 k = *n < piece ? *n : piece;
	if (k > size - at)
		k = size - at;
	memcpy(b, file + at, k);
	at += k;
	*n = k;
	return k ? FLAC__STREAM_DECODER_READ_STATUS_CONTINUE : FLAC__STREAM_DECODER_READ_STATUS_END_OF_STREAM;
}
static u32 s_sum, s_frames;
static FLAC__StreamDecoderWriteStatus Write(const FLAC__StreamDecoder *d, const FLAC__Frame *f, const FLAC__int32 *const b[], void *c)
{
	u32 i;
	for (i = 0; i < f->header.blocksize; i++)
		s_sum = s_sum * 31 + b[0][i];
	s_frames++;
	return FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE;
}
static FLAC__StreamDecoderTellStatus Tell(const FLAC__StreamDecoder *d, FLAC__uint64 *p, void *c) { *p = at; return 0; }
static FLAC__bool Eof(const FLAC__StreamDecoder *d, void *c) { return at >= size; }
static FLAC__StreamDecoderSeekStatus Seek(const FLAC__StreamDecoder *d, FLAC__uint64 p, void *c) { at = p; return Random(20) == 0; }
static FLAC__StreamDecoderLengthStatus Size(const FLAC__StreamDecoder *d, FLAC__uint64 *p, void *c) { *p = size; return 0; }
static void Metadata(const FLAC__StreamDecoder *d, const FLAC__StreamMetadata *m, void *c) {}
static void Error(const FLAC__StreamDecoder *d, FLAC__StreamDecoderErrorStatus s, void *c) {}

static void Encode(int i)
{
	static const int bits[] = {16, 16, 8, 24, 12, 20, 16}, rates[] = {48000, 44100, 8000, 11025, 96000, 65535, 655350, 22050, 12340};
	static const int blocks[] = {1024, 576, 4096, 1152, 192, 999, 16, 256};
	FLAC__StreamEncoder *e = FLAC__stream_encoder_new();
	int channels = 1 + Random(2), k, depth = bits[Random(7)], block = blocks[Random(8)], level = Random(9), kind = i % 5, v = 0, w = 0;
	int top = (1 << depth - 1) - 1;
	for (k = 0; k < N * channels; k++) {
		if (kind == 0) v = 0;
		else if (kind == 1) v = Random(2 * top) - top;
		else if (kind == 2) v = (k / channels / 50 & 1 ? top : -top) * (k % channels ? -1 : 1);
		else { w += (int)Random(2001) - 1000 - w / 20; v = w * (kind == 3 ? 1 : 7) >> (depth < 16 ? 16 - depth + 3 : 0); }
		if (kind == 4 && k % 1000 < 100) v &= ~15;
		pcm[k] = v > top ? top : v < -top ? -top : v;
	}
	size = at = 0;
	FLAC__stream_encoder_set_channels(e, channels);
	FLAC__stream_encoder_set_bits_per_sample(e, depth);
	FLAC__stream_encoder_set_sample_rate(e, rates[Random(9)]);
	FLAC__stream_encoder_set_streamable_subset(e, 0);
	FLAC__stream_encoder_set_compression_level(e, level);
	FLAC__stream_encoder_set_blocksize(e, block);
	if (Random(3) == 0)
		FLAC__stream_encoder_set_max_lpc_order(e, 1 + Random(block < 32 ? block : 32)), FLAC__stream_encoder_set_do_escape_coding(e, 1);
	if (i % 3 == 0) {
		static FLAC__StreamMetadata *list[7];
		FLAC__StreamMetadata_VorbisComment_Entry entry = {10, (FLAC__byte *)"TITLE=abcd"};
		int n = 0;
		if (!list[0]) {
			list[0] = FLAC__metadata_object_new(FLAC__METADATA_TYPE_VORBIS_COMMENT);
			FLAC__metadata_object_vorbiscomment_append_comment(list[0], entry, 1);
			FLAC__metadata_object_vorbiscomment_append_comment(list[0], entry, 1);
			list[1] = FLAC__metadata_object_new(FLAC__METADATA_TYPE_PADDING);
			list[1]->length = 300;
			list[2] = FLAC__metadata_object_new(FLAC__METADATA_TYPE_APPLICATION);
			memcpy(list[2]->data.application.id, "test", 4);
			FLAC__metadata_object_application_set_data(list[2], (FLAC__byte *)"some data", 9, 1);
			list[3] = FLAC__metadata_object_new(FLAC__METADATA_TYPE_SEEKTABLE);
			FLAC__metadata_object_seektable_template_append_spaced_points(list[3], 5, N);
			list[4] = FLAC__metadata_object_new(FLAC__METADATA_TYPE_PICTURE);
			FLAC__metadata_object_picture_set_mime_type(list[4], "image/png", 1);
			FLAC__metadata_object_picture_set_description(list[4], (FLAC__byte *)"a picture", 1);
			FLAC__metadata_object_picture_set_data(list[4], (FLAC__byte *)"not really one", 14, 1);
			list[5] = FLAC__metadata_object_new(FLAC__METADATA_TYPE_CUESHEET);
			FLAC__metadata_object_cuesheet_insert_blank_track(list[5], 0);
			list[5]->data.cue_sheet.tracks[0].number = 1;
			FLAC__metadata_object_cuesheet_track_insert_blank_index(list[5], 0, 0);
			FLAC__metadata_object_cuesheet_insert_blank_track(list[5], 1);
			list[5]->data.cue_sheet.tracks[1].number = 170;
		}
		n = 1 + i / 3 % 6;
		FLAC__stream_encoder_set_metadata(e, list, n);
	}
	if (!FLAC__stream_encoder_init_stream(e, Made, Back, Place, 0, 0))
		FLAC__stream_encoder_process_interleaved(e, pcm, N), FLAC__stream_encoder_finish(e);
	FLAC__stream_encoder_delete(e);
}

static u8 Crc8(const u8 *p, int n)
{
	int c = 0, k;
	while (n--)
		for (c ^= *p++, k = 8; k--;)
			c = c << 1 ^ (c & 0x80 ? 0x107 : 0);
	return c;
}
/* Frames that say their first sample's number, which the encoder doesn't write, with numbers of every length. */
static void Renumber(int by_sample)
{
	static const u8 numbers[][7] = {{5}, {0xC3, 0x89}, {0xE2, 0x82, 0xAC}, {0xF0, 0x9F, 0x98, 0x80}, {0xF8, 0x88, 0x80, 0x80, 0x80}, {0xFC, 0x84, 0x80, 0x80, 0x81, 0x80}, {0xFE, 0x83, 0x80, 0x80, 0x80, 0x80, 0x80}, {0xFF}, {0xE2, 0x02, 0xAC}, {0x80}};
	static const int lengths[] = {1, 2, 3, 4, 5, 6, 7, 1, 3, 1};
	u32 p, k, n, more;
	for (p = 42; p + 40 < size; p++) {
		if (file[p] != 0xFF || file[p + 1] != 0xF8)
			continue;
		more = (file[p + 2] >> 4 == 6) + 2 * (file[p + 2] >> 4 == 7) + ((file[p + 2] & 15) == 12) + 2 * ((file[p + 2] & 15) > 12);
		n = file[p + 4] < 0x80 ? 1 : 2;
		if (file[p + 4 + n + more] != Crc8(file + p, 4 + n + more))
			continue;
		k = Random(10);
		memmove(file + p + 4 + lengths[k], file + p + 4 + n, size - p - 4 - n);
		size += lengths[k] - n;
		memcpy(file + p + 4, numbers[k], lengths[k]);
		if (Random(9))
			file[p + 1] |= by_sample;
		file[p + 4 + lengths[k] + more] = Crc8(file + p, 4 + lengths[k] + more);
		p += 20;
	}
}
static void Decode(FLAC__StreamDecoder *d)
{
	int turns = 0, state;
	piece = Random(3) ? 4 + (Random(3000) & ~3) : 100000; /* odd pieces can send 1.2.1 through 2^32 bits that aren't there */
	do {
		if (!FLAC__stream_decoder_process_single(d))
			break;
		state = FLAC__stream_decoder_get_state(d);
	} while (state < FLAC__STREAM_DECODER_END_OF_STREAM && ++turns < 3000);
	at = 0;
	FLAC__stream_decoder_reset(d);
}

/* Every order, with numbers that overflow and without. */
extern void FLAC__lpc_restore_signal(const FLAC__int32 residual[], unsigned n, const FLAC__int32 c[], unsigned order, int shift, FLAC__int32 data[]);
extern void FLAC__lpc_restore_signal_wide(const FLAC__int32 residual[], unsigned n, const FLAC__int32 c[], unsigned order, int shift, FLAC__int32 data[]);
extern void FLAC__fixed_restore_signal(const FLAC__int32 residual[], unsigned n, unsigned order, FLAC__int32 data[]);
static void Restore(int i)
{
	static int residual[300], data[340], c[32];
	int k, order = 1 + i % 32, n = Random(100);
	for (k = 0; k < 300; k++)
		residual[k] = (int)Random(0) >> i % 28;
	for (k = 0; k < 32; k++)
		data[k] = (int)Random(0) >> 12, c[k] = (int)Random(0) >> 17;
	Processor(i);
	FLAC__lpc_restore_signal(residual, n, c, order, Random(16), data + 32);
	FLAC__lpc_restore_signal_wide(residual, n, c, order, Random(16), data + 32);
	FLAC__fixed_restore_signal(residual, n, i % 5, data + 32);
}
__declspec(dllexport) int Work(void)
{
	int i, k;
	for (i = 0; i < 400; i++)
		Restore(i);
	for (i = 0; i < 90; i++) {
		FLAC__StreamDecoder *d;
		Processor(i), Encode(i);
		for (k = 1; k < 9; k++)
			FailAllocation(k), FLAC__stream_decoder_new();
		FailAllocation(0);
		d = FLAC__stream_decoder_new();
		at = 0, piece = 5000;
		FLAC__stream_decoder_init_stream(d, i == 7 ? 0 : Read, i & 8 ? Seek : 0, i & 8 ? Tell : 0, i & 8 ? Size : 0, i & 8 ? Eof : 0, Write, Metadata, Error, 0);
		if (i == 7)
			continue;
		if (i % 6 < 4) { /* every kind of block is read, and the sound's sum taken; the exe doesn't have the functions that ask for it */
			extern void RespondToAll(FLAC__StreamDecoder *);
			RespondToAll(d);
			d->protected_->md5_checking = 1;
		}
		Decode(d);
		if (i % 4 > 1)
			Renumber(Random(3) != 0), Decode(d);
		if (Random(2)) { /* ID3 in front */
			memmove(file + 30, file, size), memcpy(file, "ID3\3\0\0\0\0\0\x14____________________", 30), size += 30;
			Decode(d);
		}
		for (k = 0; k < 4; k++) {
			file[i % 3 ? 42 + Random(size) : 1500 + Random(size)] ^= 1 << Random(8);
			Decode(d);
		}
		size = Random(size);
		Decode(d);
		FLAC__stream_decoder_init_stream(d, Read, 0, 0, 0, 0, Write, 0, Error, 0);
	}
	return s_frames;
}
