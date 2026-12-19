#pragma once
#include <xmmintrin.h>

// MS Store x64. These are layout descriptions, not recovered type names.
struct PoseRecord {
    float v[8]; // quaternion, weighted translation, translation weight
};
static_assert(sizeof(PoseRecord) == 32);

struct ClipPlane {
    float coeff[4];
    unsigned extra;
};
static_assert(sizeof(ClipPlane) == 20);

extern "C" void sub_142406ED0(int, const void *, float, const PoseRecord *, PoseRecord *);
extern "C" void sub_142407170(int, const void *, float, const PoseRecord *, PoseRecord *);
extern "C" int sub_141D81490(const float *, const float *, const ClipPlane *, int);

// Internal. Called only on complete groups of eight with AVX2 and OS YMM support.
void BlendGroups8(int count, const unsigned *skip, float weight, const PoseRecord *src, PoseRecord *dst);

static inline void BlendOne(float weight, const PoseRecord &input, PoseRecord &output)
{
    const float *s = input.v;
    float *d = output.v;
    float dot = s[0]*d[0] + s[1]*d[1] + s[2]*d[2] + s[3]*d[3];
    float len = s[0]*s[0] + s[1]*s[1] + s[2]*s[2] + s[3]*s[3];
    if (len != 0.f) {
        // Keep the original approximation, including its rounding at each operation.
        unsigned bits;
        __builtin_memcpy(&bits, &len, 4);
        bits = 0x5f3759dfu - (unsigned)((int)bits >> 1);
        float x;
        __builtin_memcpy(&x, &bits, 4);
        float k = (1.5f - 0.5f*len*x*x)*x*weight;
        for (int j = 0; j < 4; ++j)
            d[j] += (dot < 0.f ? -s[j] : s[j])*k;
    }
    if (s[7] != 0.f) {
        float k = weight/s[7];
        for (int j = 4; j < 7; ++j)
            d[j] += s[j]*k;
        d[7] += weight;
    }
}

// P0063. Both pose arrays are outputs. P0064 uses a 16-byte FX plane stride.
extern "C" void sub_1424073B0(PoseRecord *, PoseRecord *, float, int, const void *);
extern "C" void sub_1424076D0(PoseRecord *, PoseRecord *, float, int);
extern "C" bool sub_141574CB0(const void *, unsigned, const float *, const float *, float);
void AddGroups8(int, const unsigned *, float, PoseRecord *, PoseRecord *);

static inline void AddOne(float weight, PoseRecord &base, PoseRecord &delta)
{
    float *d = base.v, *s = delta.v;
    float len = s[0]*s[0] + s[1]*s[1] + s[2]*s[2] + s[3]*s[3];
    if (len != 0.f) {
        float root = _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(len)));
        float inv = 1.f/root, scale = root*weight;
        float w = d[3], y = d[1], z = d[2];
        // The Store loop reads base X after normalizing delta X, relevant for aliasing.
        s[0] *= inv;
        float x = d[0];
        s[1] *= inv;
        s[2] *= inv;
        s[3] *= inv;
        float a = s[0] *= scale;
        float b = s[1] *= scale;
        float c = s[2] *= scale;
        float t = s[3] = s[3]*scale + (1.f - scale);
        d[0] = t*x + a*w + y*c - z*b;
        d[1] = w*b - x*c + y*t + a*z;
        d[2] = x*b + w*c - a*y + z*t;
        d[3] = w*t - x*a - y*b - z*c;
    }
    for (int j = 4; j < 7; ++j)
        d[j] += weight*s[j];
}
