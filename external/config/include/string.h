#pragma once
#include <stddef.h>
void *memcpy(void *dst, const void *src, size_t n);
void *memmove(void *dst, const void *src, size_t n);
void *memset(void *dst, int value, size_t n);
int memcmp(const void *a, const void *b, size_t n);
void *memchr(const void *s, int c, size_t n);
int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, size_t n);
char *strchr(const char *s, int c);
char *strrchr(const char *s, int c);
char *strstr(const char *s, const char *part);
char *strncpy(char *dst, const char *src, size_t n);

/* the exe has it inlined and doesn't import it */
static __inline size_t t7_strlen(const char *s)
{
    size_t n = 0;
    while (s[n])
        n++;
    return n;
}
#define strlen t7_strlen
