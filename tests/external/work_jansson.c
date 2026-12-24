#include "jansson_private.h"
#include "work.h"
#include <string.h>
#include <stdarg.h>
typedef struct { const char *name; json_t *root; json_error_t error; char open; int uses; } Document;
extern char JSON_Parse(const char *name, const char *text, int size, Document *);
extern int JSON_Print(Document *, char *out, int size);
extern int do_dump(const json_t *, size_t flags, int depth, json_dump_callback_t, void *);
extern int JSON_Unpack(json_t *, const char *format, ...);
extern char JSON_SetString(json_t *, const char *);
static char text[40000], out[60000];
static int n;
static void Put(const char *s) { while (*s && n < 30000) text[n++] = *s++; }
static void Space(void) { while (!Random(4)) Put(Random(2) ? " " : Random(2) ? "\n" : "\t\r"); }
static void String(void)
{
	static const char *parts[] = {"a", "key", "\\n", "\\\"", "\\\\", "\\/", "\\b\\f\\r\\t", "\\u00e9", "\\u20AC", "\\ud83d\\ude00", "\xC3\xA9", "\xE2\x82\xAC", "\xF0\x9F\x98\x80", "z{}[]"};
	int k = Random(8);
	Put("\"");
	while (k--)
		Put(parts[Random(14)]);
	Put("\"");
}
static void Value(int depth)
{
	static const char *numbers[] = {"0", "-1", "123456789", "9223372036854775807", "-9223372036854775808", "0.5", "-1.25e-7", "1E+20", "3.0", "42e2"};
	int k = Random(depth > 5 ? 5 : 8), c;
	Space();
	if (k == 0) Put(numbers[Random(10)]);
	else if (k == 1) Put("true");
	else if (k == 2) Put(Random(2) ? "false" : "null");
	else if (k < 5) String();
	else {
		int object = k == 5 || !depth && k == 6;
		Put(object ? "{" : "[");
		for (c = Random(9); c--;) {
			if (object) { Space(); String(); Space(); Put(":"); }
			Value(depth + 1);
			if (c) Put(",");
		}
		Space();
		Put(object ? "}" : "]");
	}
	Space();
}
static void Read(int size)
{
	static const size_t flags[] = {0, JSON_INDENT(3), JSON_COMPACT, JSON_ENSURE_ASCII, JSON_PRESERVE_ORDER, JSON_SORT_KEYS | JSON_INDENT(1), JSON_ENCODE_ANY, JSON_ENSURE_ASCII | JSON_PRESERVE_ORDER | JSON_COMPACT};
	Document d;
	int i;
	memset(&d, 0, sizeof d);
	if (JSON_Parse("test", text, size, &d)) {
		for (i = 0; i < 3; i++)
			JSON_Print(&d, out, Random(6) ? sizeof out : Random(300));
		for (i = 0; i < 4; i++) { /* the game always writes without options */
			strbuffer_t b;
			strbuffer_init(&b);
			do_dump(d.root, flags[Random(8)], 0, 0, &b);
			strbuffer_close(&b);
		}
		FailAllocation(0);
		json_delete(d.root);
	}
	FailAllocation(0);
}
__declspec(dllexport) int Work(void)
{
	int i, k;
	for (i = 0; i < 400; i++) {
		n = 0;
		if (Random(9)) { text[n++] = '['; Value(0); text[n++] = ']'; } else Value(0);
		Read(n);
		for (k = 0; k < 4; k++) {
			text[Random(n)] = Random(3) ? "{}[]\",:0e\\u-.tn"[Random(15)] : Random(256);
			Read(n - Random(2) * Random(n));
		}
	}
	for (i = 0; i < 60; i++) {
		json_t *o = json_object(), *a = json_array(), *v, *w;
		char key[8] = "key00";
		int x, y;
		double z;
		const char *s;
		Document d;
		for (k = 0; k < 40 && o && a; k++) {

			key[3] = '0' + Random(4), key[4] = '0' + Random(10);
			v = json_string_nocheck("a text");
			if (v) JSON_SetString(v, k % 7 ? "another" : k % 2 ? 0 : "\xFF");
			if (k & 1)
				json_object_set_new(k % 11 ? o : a, k % 13 ? key : k & 2 ? 0 : "\xC0", v);
			else
				json_object_set_new_nocheck(k % 10 ? o : 0, key, v);
			json_array_append_new(k % 9 ? a : o, k % 8 ? json_string_nocheck(key) : 0);
			json_object_get(k % 10 ? o : a, key);
			utf8_check_string(k % 5 ? key : "\xE2\x82\xAC\xF4\x90\x80\x80");
			json_array_size(k % 6 ? a : 0), json_array_size(o);
		}
		FailAllocation(1), json_object(), FailAllocation(2), json_object(), FailAllocation(1), json_array(), FailAllocation(2), json_array(), FailAllocation(0);
		json_string_nocheck(0);
		{ json_t *loop = json_array(); strbuffer_t b; json_array_append_new(loop, json_incref(loop)); strbuffer_init(&b); do_dump(loop, 0, 0, 0, &b); strbuffer_close(&b); }
		memset(&d, 0, sizeof d);
		d.root = o;
		JSON_Print(&d, out, sizeof out);
		json_object_set_new(o, "self", json_array());
		json_delete(o), json_delete(a), json_delete(0);
		strcpy(text, "{\"i\": 5, \"b\": true, \"f\": 1.5, \"s\": \"text\", \"n\": null, \"a\": [1, 2, [3, \"x\"], {\"i\": 7}], \"o\": {\"i\": 9, \"s\": \"y\"}}");
		memset(&d, 0, sizeof d);
		JSON_Parse("unpack", text, strlen(text), &d);
		if (!d.root)
			continue;
		{
			static const char *formats[] = {"{s:i s:b}", "{s:s, s:F}", "{s:I}", "{s:o}", "{s:O}", "{s:n}", "{s:[i,i,*]}", "{s:[ii[is]{s:i}]}", "{s:{s:i s:s!}}", "{s:{s:i!}}", "{s:i!}", "{s?i s:i}",
				"[i]", "i", "{", "{s", "{s:", "{s:q}", "{i:i}", "{s:i", "{s:[i", "{s:i}}", "", 0, "{s:f}", "{s:s}", "{s:b}", "{s:[i!]}", "{s:[ii[is]{s:i}i]}", "{!s}", "{*s:i}", "{s:i*}"};
			static const char *names[] = {"i", "b", "s", "f", "n", "a", "o", "none"};
			static union { long long i; double d; void *p; } r[12];
			const char *f = formats[i % 32];
			const char *first = f && f[4] == '[' || f && f[3] == '[' ? "a" : f && f[3] == '{' ? "o" : i % 32 == 1 ? "s" : i % 32 == 5 ? "n" : names[i / 32 * Random(8)];
			FailAllocation(i % 7 ? 0 : 1 + Random(4));
			JSON_Unpack(d.root, f, first, &r[0], i % 32 == 1 ? "f" : i % 32 == 7 ? (void *)&r[1] : i % 32 < 8 ? "b" : (void *)&r[1], &r[2], &r[3], "i", &r[4], &r[5], &r[6]);
			FailAllocation(0);
			JSON_Unpack(d.root, "{s:{s:i s:s!}}", "o", "i", &r[0], "s", &r[1]);
			JSON_Unpack(d.root, "{s:[ii[is]{s:i}]}", "a", &r[0], &r[1], &r[2], &r[3], "i", &r[4]);
			JSON_Unpack(d.root, "{s:n s:f s:F s:I s:o s:O s:b}", "n", "f", &r[0], "i", &r[1], "i", &r[2], "a", &r[3], "s", &r[4], "b", &r[5]);
		}
		json_delete(d.root);
	}
	return i;
}
