#pragma once
#include <stddef.h>
#define EXIT_FAILURE 1
#define EXIT_SUCCESS 0
#define RAND_MAX 32767
void *malloc(size_t size);
void *calloc(size_t count, size_t size);
void *realloc(void *block, size_t size);
void free(void *block);
void qsort(void *base, size_t count, size_t size, int (*compare)(const void *, const void *));
double strtod(const char *text, char **end);
long strtol(const char *text, char **end, int base);
long long _strtoi64(const char *text, char **end, int base);
#define strtoll _strtoi64
unsigned long strtoul(const char *text, char **end, int base);
char *getenv(const char *name);
void abort(void);
void exit(int code);
int rand(void);
int atoi(const char *text);
#define abs(x) __builtin_abs(x)
#define labs(x) __builtin_labs(x)
#define _byteswap_ushort(x) __builtin_bswap16(x)
#define _byteswap_ulong(x) __builtin_bswap32(x)
#define _byteswap_uint64(x) __builtin_bswap64(x)
