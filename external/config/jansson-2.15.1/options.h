/* jansson 2.15.1 for the enhanced build (included ahead of every file of its). This repo's own, but for hashtable.h. */
#pragma once
#define HAVE_CONFIG_H 1
#define JANSSON_USING_CMAKE 1

/* the exe's names belong to enhanced/json/jansson.cpp */
#define utf8_check_string j2151_utf8_check_string
#define json_object j2151_object
#define json_object_get j2151_object_get
#define json_object_set_new j2151_object_set_new
#define json_object_set_new_nocheck j2151_object_set_new_nocheck
#define json_array j2151_array
#define json_array_append_new j2151_array_append_new
#define json_string_nocheck j2151_string_nocheck
#define json_delete j2151_delete

#include "../../jansson-2.15.1/src/jansson.h"
#include "game_hashtable.h"
#define snprintf t7_snprintf
#define vsnprintf t7_vsnprintf
int t7_snprintf(char *out, size_t size, const char *format, ...);
int t7_vsnprintf(char *out, size_t size, const char *format, va_list args);

/* nothing here reads a file */
#define stdin ((FILE *)0)
#define strerror(error) ""
