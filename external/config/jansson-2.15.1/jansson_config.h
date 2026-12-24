/* What jansson 2.15.1's CMake makes of its jansson_config.h.cmake for Windows x64. */
#ifndef JANSSON_CONFIG_H
#define JANSSON_CONFIG_H
#include <stdint.h>
#define JSON_INTEGER_IS_LONG_LONG 1
#define JSON_INLINE __inline
#define json_int_t long long
#define json_strtoint _strtoi64
#define JSON_INTEGER_FORMAT "I64d"
#define JSON_HAVE_ATOMIC_BUILTINS 1
#define JSON_HAVE_SYNC_BUILTINS 1
#define JSON_PARSER_MAX_DEPTH 2048
#endif
