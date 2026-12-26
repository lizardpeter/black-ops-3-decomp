// universal/q_string.cpp (Microsoft Store build, names from the PS4 beta)
#include "universal/q_string.h"
#include "universal/q_shared.h"

// 1423B4530
const char *Com_GetExtensionSubString(const char *path)
{
	const char *dot = nullptr;
	for (; *path; ++path)
	{
		if (*path == '.')
			dot = path;
		else if (*path == '/' || *path == '\\')
			dot = nullptr;
	}
	return dot ? dot : path;
}

// The Store build inlines the length scans in all three callers.
static int StringLength(const char *str)
{
	const char *end = str;
	while (*end)
		++end;
	return (int)(end - str);
}

// 1423B4640
unsigned int I_atoui(const char *str)
{
	if (!str || !*str)
		return 0;

	unsigned int value = 0;
	const int length = StringLength(str);
	for (int i = 0; i < length; ++i)
	{
		unsigned int digit = str[i] - '0';
		if (digit > 9)
			return 0;
		unsigned int next = 10 * value + digit;
		// Only a decrease is treated as overflow in the original.
		if (next < value)
			return ~0u;
		value = next;
	}
	return value;
}

// 1423B46F0
void I_strncpy(char *dest, size_t destsize, const char *src, size_t count)
{
	if (!dest || !destsize)
		return;
	if (!src || !count)
	{
		*dest = 0;
		return;
	}
	const size_t limit = count < destsize ? count : destsize;
	for (size_t i = 0; i < limit; ++i)
		if (!(dest[i] = src[i]))
			return;
	dest[count < destsize ? count : destsize - 1] = 0;
}

// 1423B4A00
bool I_strendswith(const char *str, const char *suffix)
{
	const int length = StringLength(str);
	const int n = StringLength(suffix);
	return length >= n && !I_strncmp(str + length - n, suffix, 0x7FFFFFFF);
}

// 1423B4AA0
bool I_strstartswith(const char *str, const char *prefix)
{
	const int n = StringLength(prefix);
	return StringLength(str) >= n && !I_strncmp(str, prefix, n);
}

// The Store executable supplies its CRT vsnprintf wrapper at 140096E00.
// The Windows x64 va_list is a pointer to eight-byte argument slots.
extern "C" int vsnprintf(char *dest, size_t size, const char *format, char *args);

// 1423B4570. The call sites in this build use only the .cfg extension.
void sub_1423B4570(char *path, int size)
{
	const char *end = path;
	while (*end)
		++end;
	for (const char *p = end - 1; p != path && *p != '/'; --p)
		if (*p == '.')
			return;
	char copy[64];
	I_strcpy(copy, sizeof(copy), path);
	Com_sprintf(path, size, "%s%s", copy, ".cfg");
}

// 1423B4C10
int Com_sprintf(char *dest, size_t size, const char *format, ...)
{
	__builtin_va_list args;
	__builtin_va_start(args, format);
	int written = vsnprintf(dest, size, format, args);
	__builtin_va_end(args);
	dest[size - 1] = 0;
	return written;
}

// 1423B4C40
int Com_sprintfPos(char *dest, int size, int *position, const char *format, ...)
{
	__builtin_va_list args;
	__builtin_va_start(args, format);
	int written = Com_vsprintfPos(dest, size, position, format, args);
	__builtin_va_end(args);
	return written;
}

// 1423B4C60
int Com_vsprintfPos(char *dest, int size, int *position, const char *format, char *args)
{
	int pos = *position;
	if (pos >= size - 1)
		return -1;
	int available = size - pos;
	int written = vsnprintf(dest + pos, available, format, args);
	dest[size - 1] = 0;
	if (written == available || written == -1)
		*position = size - 1;
	else
		*position += written;
	return written;
}

// 1423B4DC0
char *sub_1423B4DC0(char *dest, size_t size, const char *format, ...)
{
	__builtin_va_list args;
	__builtin_va_start(args, format);
	vsnprintf(dest, size, format, args);
	__builtin_va_end(args);
	dest[size - 1] = 0;
	return dest;
}
