#pragma once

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
