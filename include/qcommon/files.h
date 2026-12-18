// qcommon/files.h: the game's file system, as far as reconstructed code calls it. Names are the community clients'
// and the PS4 symbol builds' (records/names.tsv).
#pragma once

#include <stdio.h>

// 1423847F0 / 1423848D0: open <game folder>\<dir>\<filename> for reading / writing (binary); null on failure
FILE *FS_FOpenFileReadFromDir(const char *filename, const char *dir);
FILE *FS_FOpenFileWriteToDir(const char *filename, const char *dir);
// 1423853B0: fprintf to a file opened by the file system
void FS_Printf(FILE *file, const char *fmt, ...);
