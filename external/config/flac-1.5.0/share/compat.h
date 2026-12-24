/* In place of FLAC 1.5.0's include/share/compat.h, which brings in the Windows runtime's file headers. The enhanced
   build only decodes from memory (stream_decoder_t7.c), so the file functions are declared, never linked. */
#ifndef FLAC__SHARE__COMPAT_H
#define FLAC__SHARE__COMPAT_H
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define FLAC__off_t long long
#define FLAC__OFF_T_MAX INT64_MAX
#define FLAC__U64L(x) x##ULL
#define flac_restrict __restrict
#define PRIu64 "llu"
#define M_LN2 0.69314718055994530942

#define SEEK_SET 0
#define stdin ((FILE *)0)
size_t fread(void *buffer, size_t size, size_t count, FILE *stream);
int feof(FILE *stream);
int ferror(FILE *stream);
#define fseeko _fseeki64
#define ftello _ftelli64
int _fseeki64(FILE *stream, long long offset, int origin);
long long _ftelli64(FILE *stream);
int fileno(FILE *stream);
int _fileno(FILE *stream);
int _setmode(int file, int mode);
#define _O_BINARY 0x8000
struct flac_stat_s { long long st_size; unsigned short st_mode; };
int flac_fstat(int file, struct flac_stat_s *out);
#define flac_fopen fopen
#endif
