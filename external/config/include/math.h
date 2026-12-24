#pragma once
double log(double x);
double pow(double x, double y);
double floor(double x);
double ceil(double x);
#define fabs(x) __builtin_fabs(x)
#define HUGE_VAL __builtin_huge_val()
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
