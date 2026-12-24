#pragma once
#include_next <math.h>
double exp(double x);
double sin(double x);
double cos(double x);
double atan(double x);
double sqrt(double x);
double fmod(double x, double y);
#define M_PI 3.14159265358979323846
#define M_LN2 0.69314718055994530942
double frexp(double x, int *exponent);
double ldexp(double x, int exponent);
