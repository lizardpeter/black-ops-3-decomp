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
