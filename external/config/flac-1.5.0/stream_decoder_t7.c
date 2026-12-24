/* Upstream's stream_decoder.c, unmodified, with the four functions the exe calls under names of their own (the exe's
   names belong to enhanced/sound/flac_decoder.cpp) and one function that needs its private structure. */
#define FLAC__stream_decoder_new flac150_new
#define FLAC__stream_decoder_init_stream flac150_init_stream
#define FLAC__stream_decoder_process_single flac150_process_single
#define FLAC__stream_decoder_reset flac150_reset
#include "../../flac-1.5.0/src/libFLAC/stream_decoder.c"

_Static_assert(offsetof(FLAC__StreamDecoder, protected_) == 0 && offsetof(FLAC__StreamDecoderProtected, state) == 0 &&
               sizeof(FLAC__StreamDecoderState) == 4 && FLAC__STREAM_DECODER_END_OF_STREAM == 4,
               "the exe's FLAC__stream_decoder_get_state reads this");

/* Since 1.4 a frame number that doesn't follow the last one makes the decoder write silence for what is missing, up to
   50 frames in one call. Forgetting the last frame keeps it to what 1.2.1 does: a damaged frame is left out. */
void flac150_forget_last_frame(FLAC__StreamDecoder *decoder)
{
	decoder->private_->last_frame_is_set = false;
}
