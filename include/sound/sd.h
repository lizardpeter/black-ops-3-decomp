// sound/sd.h: Store audio driver state.
#pragma once

#include "sound/snd_bank.h"

struct sd_stream_buffer
{
	volatile int refCount;
	const char *filename;
	unsigned int filenameHash;
	long long offset;
	long long readSize;
	unsigned int requestLatency;
	unsigned int requestStartTime;
	unsigned int requestEndTime;
	int requestId;
	void *data;
	int valid;
	int error;
	int primed;
	int preloadExpires;
	int invalidateBuffer;
};
static_assert(sizeof(sd_stream_buffer) == 0x58, "stream buffer");

struct sd_stream
{
	int used;
	const char *filename;
	unsigned int filenameHash;
	sd_stream_buffer primeBuffer;
	sd_stream_buffer *ioBuffer;
	sd_stream_buffer *lastBuffer;
	sd_stream_buffer *buffers[2];
	int buffersSubmitted[2];
	long long readOffset;
	void *primeData;
	int primeSize;
	const SndAssetBankEntry *entry;
	int fileHandle;
};
static_assert(sizeof(sd_stream) == 0xC0, "stream");

struct sd_stream_globals
{
	sd_stream streamPool[48];
	sd_stream_buffer streamBufferPool[48];
	char pad3480[8];
	int streamIoActive;
	char pad348C[12];
	int streamStarvationCount;
};
extern sd_stream_globals g_sd_stream_globals;

struct sd_source
{
	SndAssetBankEntry entry;
	const void *loadedData;      // +0x28
	sd_stream *stream;
	int primed;
	int error;
	int eos;
};

struct sd_decoder_output
{
	float buffer[8192];
	unsigned int head;
	unsigned int count;
	int starving;
};

struct sd_decoder
{
	int state;
	void *instance;
	sd_source source;            // +0x10
	const void *lastBuffer;      // +0x58
	unsigned long long framesDecoded;
	int eos;
	int error;
	int starvingVoiceIndex;
	int done;
	unsigned int format;
	char pad7C[4];
	sd_decoder_output output;    // +0x80
	char pad808C[0x8100 - 0x808C];
	float pitchFraction;
	char pad8104[0x7C];
};
static_assert(sizeof(sd_decoder) == 0x8180, "decoder");
static_assert(__builtin_offsetof(sd_decoder, format) == 0x78, "decoder format");

struct sd_decoder_interface
{
	char pad00[0x10];
	void (*Lock)(sd_decoder *);
	void (*Unlock)(sd_decoder *);
	unsigned int (*QueryAvailableData)(sd_decoder *, unsigned int);
	bool (*BufferComplete)(sd_decoder *, const void *);
	bool (*BufferReady)(sd_decoder *);
	void (*BufferSubmit)(sd_decoder *, const void *, long long, bool);
	void (*Consume)(sd_decoder *, unsigned int, float *);
	int (*Free)(sd_decoder *);
	void (*Create)(sd_decoder *, const SndAssetBankEntry *);
	int (*DecodeFrameCount)(sd_decoder *);
	void (*ThreadUpdate)();
	void (*Frame)();
};

struct sd_voice
{
	char pad00[0x20];
	unsigned long long unknown20;
	char pad28[0x80];
	sd_decoder *decoder;
	sd_decoder *secondaryDecoder;
	char padB8[0x1F0 - 0xB8];
};
static_assert(sizeof(sd_voice) == 0x1F0, "voice");

struct sd_voice_param
{
	int state;
	sd_voice_param *next;
};

struct FLAC__StreamDecoder;

struct sd_flac
{
	unsigned int inputOffset;
	const unsigned char *input[2];
	unsigned int inputSize[2];
	short samples[8192];                  // +0x20
	unsigned int readFrame;               // +0x4020
	unsigned int writeFrame;
	unsigned int available;
	unsigned int framesWritten;
	int initialized;                      // +0x4030
	bool eos;
	bool looping;
	bool singleBuffer;
	bool ended;
	unsigned int frameCount;
	unsigned int channels;
	unsigned int size;
	unsigned int bytesRead;
	unsigned int bytesThisFrame;
	FLAC__StreamDecoder *decoder;         // +0x4050
	char pad4058[8];
};
static_assert(sizeof(sd_flac) == 0x4060, "FLAC decoder state");

struct SdGlobals
{
	char pad00[0x3420];
	sd_decoder_interface decoderInterfaces[11];  // +0x3420
	char pad38F0[0x10];
	sd_decoder decoderPool[288];                 // +0x3900
	sd_flac flac[288];                           // +0x91E900
	volatile int decodeThreadActive;             // +0xDA5500
	char padDA5504[4];
	float decodeProcessTime;
	float decodeThreadWaitTime;
	void *decodeEvent;
	sd_voice_param *voiceParamFreeList;          // +0xDA5518
	char padDA5520[0xDBE180 - 0xDA5520];
	sd_voice voicePool[144];                     // +0xDBE180
	int voiceYearnsToBeFree[144];                // +0xDCF880
	char padDCFAC0[0x40];
	sd_voice_param *voiceNewParam[144];          // +0xDCFB00
	sd_voice_param *voiceParam[144];             // +0xDCFF80
	char padDD0400[0x1096280 - 0xDD0400];
	sd_voice *voices[96];                        // +0x1096280
	char pad1096580[0x80];
	int voiceParamInUse;                         // +0x1096600
};
static_assert(__builtin_offsetof(SdGlobals, voicePool) == 0xDBE180, "driver voices");
static_assert(__builtin_offsetof(SdGlobals, voiceParamInUse) == 0x1096600, "voice parameters");
extern SdGlobals g_sd;

void SD_SourceShutdown(bool invalidateStreams, sd_source *source);
void SD_SourceUpdate(sd_source *source, sd_decoder *decoder);
bool sub_14265A680(sd_decoder *decoder, sd_source *source, sd_decoder_output *output);
