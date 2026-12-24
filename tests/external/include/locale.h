#pragma once
#define LC_ALL 0
#define LC_NUMERIC 4
struct lconv { char *decimal_point; };
struct lconv *localeconv(void);
char *setlocale(int category, const char *locale);
