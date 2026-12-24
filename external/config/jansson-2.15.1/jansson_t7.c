/* jansson 2.15.1 for enhanced/json/jansson.cpp: the game's structures, the system's random numbers and the exe's printf.
   This repo's own. */
#include "jansson_private.h"
#include "utf.h"
#include <stdarg.h>
#include <string.h>

#define AT(type, member, offset) _Static_assert(offsetof(type, member) == offset, #type "." #member)
/* what the game reads, and makes itself */
AT(json_t, refcount, 8);
AT(json_string_t, value, 0x10);
AT(json_integer_t, value, 0x10);
AT(json_real_t, value, 0x10);
_Static_assert(sizeof(json_integer_t) == 0x18 && sizeof(json_real_t) == 0x18, "made with 0x18 bytes");
AT(json_array_t, size, 0x10);
AT(json_array_t, entries, 0x18);
AT(json_array_t, table, 0x20);
AT(json_object_t, hashtable.size, 0x10);
AT(json_object_t, hashtable.ordered_list, 0x28);
_Static_assert(offsetof(struct hashtable_pair, value) - offsetof(struct hashtable_pair, ordered_list) == 0x10 &&
               offsetof(struct hashtable_pair, key) - offsetof(struct hashtable_pair, ordered_list) == 0x20, "members");
_Static_assert(sizeof(json_error_t) == 0xFC, "json_error_t");

long __stdcall BCryptGenRandom(void *algorithm, unsigned char *out, unsigned long size, unsigned long flags);
int __stdio_common_vsprintf(unsigned long long options, char *out, size_t size, const char *format, void *locale, va_list args);

/* in place of hashtable_seed.c, which wants the old CryptoAPI */
volatile uint32_t hashtable_seed = 0;

void json_object_seed(size_t seed)
{
	uint32_t made = (uint32_t)seed;
	if (hashtable_seed)
		return;
	if (!made)
		BCryptGenRandom(0, (unsigned char *)&made, sizeof(made), 2 /* the system's preferred */);
	__sync_bool_compare_and_swap(&hashtable_seed, 0, made ? made : 1);
}

int t7_vsnprintf(char *out, size_t size, const char *format, va_list args)
{
	const int n = __stdio_common_vsprintf(2 /* the length it needs, as the standard has it */, out, size, format, 0, args);
	return n < 0 ? -1 : n;
}

int t7_snprintf(char *out, size_t size, const char *format, ...)
{
	va_list args;
	int n;
	va_start(args, format);
	n = t7_vsnprintf(out, size, format, args);
	va_end(args);
	return n;
}

int j2151_utf8_check(const char *text)
{
	return j2151_utf8_check_string(text, strlen(text));
}

/* the game's allocator (141F02B1C sets it), from which it also makes values and strings itself */
void j2151_set_up(void *(*take)(size_t), void (*give)(void *))
{
	json_set_alloc_funcs(take, give);
	json_object_seed(0);
}
