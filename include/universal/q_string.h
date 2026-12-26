// universal/q_string.h
#pragma once

#include <string.h>

const char *Com_GetExtensionSubString(const char *path);
unsigned int I_atoui(const char *str);
void I_strncpy(char *dest, size_t destsize, const char *src, size_t count);
bool I_strendswith(const char *str, const char *suffix);
bool I_strstartswith(const char *str, const char *prefix);

int Com_sprintf(char *dest, size_t size, const char *format, ...);
int Com_sprintfPos(char *dest, int size, int *position, const char *format, ...);
int Com_vsprintfPos(char *dest, int size, int *position, const char *format, char *args);
