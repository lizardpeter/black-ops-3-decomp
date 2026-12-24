#pragma once
struct stat { long long st_size; int st_mode; long long st_atime, st_mtime; };
int fstat(int file, struct stat *s);
int stat(const char *name, struct stat *s);
