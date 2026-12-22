// VC11 (VS2012) x64 CRT, as the original binary links it.
//
// Build environment, not game source. Declarations only: in the hybrid build each one resolves to the
// original binary's CRT routine by its MAP name (see math.h). Add functions here as reconstructed code needs them.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

int rand(void);
void *malloc(unsigned long long size);
void *realloc(void *block, unsigned long long size);
void free(void *block);
void qsort(void *base, unsigned long long count, unsigned long long size, int (*compare)(const void *, const void *));
unsigned long long wcstombs(char *dest, const wchar_t *source, unsigned long long count);
int *_errno(void);
void _invalid_parameter_noinfo(void);

#ifdef __cplusplus
}
#endif
