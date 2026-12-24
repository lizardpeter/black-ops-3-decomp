#pragma once
#include_next <stdio.h>
#define stdin ((FILE *)1)
#define stdout ((FILE *)2)
#define stderr ((FILE *)3)
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#define BUFSIZ 512
int fprintf(FILE *stream, const char *format, ...);
int printf(const char *format, ...);
int fseek(FILE *stream, long offset, int origin);
int fseeko(FILE *stream, long offset, int origin);
long ftell(FILE *stream);
long ftello(FILE *stream);
int ferror(FILE *stream);
int feof(FILE *stream);
int fputs(const char *text, FILE *stream);
int fputc(int c, FILE *stream);
int putc(int c, FILE *stream);
int getc(FILE *stream);
int remove(const char *name);
int rename(const char *from, const char *to);
FILE *tmpfile(void);
int sscanf(const char *text, const char *format, ...);
int snprintf(char *buffer, size_t size, const char *format, ...); /* a double goes in both registers only with a prototype */
int _snprintf(char *buffer, size_t size, const char *format, ...);
#define _IONBF 4
int setvbuf(FILE *stream, char *buffer, int mode, size_t size);
