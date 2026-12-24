// The game's JSON, enhanced (P0100, B0150): jansson 2.15.1 instead of the exe's 2.4.
//
// The replies of the publisher's servers (messages, promotions, inventory) and the statistics the game sends are JSON.
// The game also makes numbers itself, walks arrays and objects and changes values in place, so the structures stay
// where they were (external/config/jansson-2.15.1). What the exe keeps is json_array_size and json_array_grow, on the
// same arrays, and the game's own small functions around these.
#include <stdarg.h>
#include <stddef.h>

struct json_t;
typedef void *(*JsonTake)(size_t);
typedef void (*JsonGive)(void *);
extern JsonTake json_malloc_func;  // 143112F10
extern JsonGive json_free_func;    // 143112F18

struct json_error_t
{
	int line, column, position;
	char source[80], text[160];
};

struct JsonDocument  // the game's; what it takes as "a JSON"
{
	const char *name;
	json_t *root;
	json_error_t error;
	bool open;
	int uses;
};
static_assert(offsetof(JsonDocument, error) == 0x10 && offsetof(JsonDocument, open) == 0x10C && offsetof(JsonDocument, uses) == 0x110, "JsonDocument");

enum { JSON_DISABLE_EOF_CHECK = 2 };

extern "C" {
void j2151_set_up(JsonTake take, JsonGive give);
int j2151_utf8_check(const char *text);
json_t *j2151_object();
json_t *j2151_object_get(const json_t *object, const char *key);
int j2151_object_set_new(json_t *object, const char *key, json_t *value);
int j2151_object_set_new_nocheck(json_t *object, const char *key, json_t *value);
json_t *j2151_array();
int j2151_array_append_new(json_t *array, json_t *value);
json_t *j2151_string_nocheck(const char *value);
void j2151_delete(json_t *json);
int json_string_set(json_t *string, const char *value);
json_t *json_loadb(const char *buffer, size_t size, size_t flags, json_error_t *error);
int json_vunpack_ex(json_t *root, json_error_t *error, size_t flags, const char *format, va_list args);
char *json_dumps(const json_t *json, size_t flags);

static void SetUp()
{
	j2151_set_up(json_malloc_func, json_free_func);
}

int utf8_check_string(const char *text) { return j2151_utf8_check(text); }  // 14009A500
json_t *json_object_get(const json_t *object, const char *key) { return j2151_object_get(object, key); }  // 14009A650

// 14009A5F0
json_t *json_object()
{
	SetUp();
	return j2151_object();
}

// 14009A6E0
int json_object_set_new_nocheck(json_t *object, const char *key, json_t *value)
{
	SetUp();
	return j2151_object_set_new_nocheck(object, key, value);
}

// 14009A770
int json_object_set_new(json_t *object, const char *key, json_t *value)
{
	SetUp();
	return j2151_object_set_new(object, key, value);
}

// 14009A7F0
json_t *json_array()
{
	SetUp();
	return j2151_array();
}

// 14009A930
int json_array_append_new(json_t *array, json_t *value)
{
	SetUp();
	return j2151_array_append_new(array, value);
}

// 14009A9C0
json_t *json_string_nocheck(const char *value)
{
	SetUp();
	return j2151_string_nocheck(value);
}

// 14009AA60
void json_delete(json_t *json)
{
	SetUp();
	j2151_delete(json);
}
}

// 141EA4B70 (name made up): json_string_set, inlined there. The current strings have a length too.
bool JSON_SetString(json_t *string, const char *value)
{
	SetUp();
	return json_string_set(string, value) == 0;
}

// 141EA4EA0 (name made up)
int JSON_Unpack(json_t *json, const char *format, ...)
{
	SetUp();
	json_error_t error;
	va_list args;
	va_start(args, format);
	const int result = json_vunpack_ex(json, &error, 0, format, args);
	va_end(args);
	return result;
}

// 141EA4FE0 (name made up): the text's length, -1 when it doesn't fit with its end. Always without options: its callers
// pass three arguments, and it gives do_dump 0.
int JSON_Print(JsonDocument *json, char *out, int size)
{
	SetUp();
	char *const text = json_dumps(json->root, 0);
	if (text == nullptr)
		return -1;
	int length = 0;
	while (text[length] != '\0')
		++length;
	const bool fits = length < size;
	for (int i = 0; fits && out != nullptr && i <= length; ++i)
		out[i] = text[i];
	json_free_func(text);
	return fits ? length : -1;
}

// 141EA5150 (name made up). What follows the first value is ignored, as before; values more than 2048 deep are refused,
// where the original went on until the stack ran out.
bool JSON_Parse(const char *name, const char *text, int size, JsonDocument *json)
{
	if (name == nullptr || text == nullptr || json->open)
		return false;
	SetUp();
	json->root = json_loadb(text, size, JSON_DISABLE_EOF_CHECK, &json->error);
	if (json->root == nullptr)
		return false;
	json->name = name;
	json->open = true;
	json->uses = 1;
	return true;
}
