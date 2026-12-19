// P0062. One box, four planes at once. SSE2 is part of the x64 baseline.
#include "pose.h"
#include <xmmintrin.h>

static inline __m128 Corner(__m128 coefficient, float low, float high)
{
    __m128 positive = _mm_cmpge_ps(coefficient, _mm_setzero_ps());
    return _mm_or_ps(_mm_and_ps(positive, _mm_set1_ps(high)), _mm_andnot_ps(positive, _mm_set1_ps(low)));
}

extern "C" int sub_141D81490(const float *lo, const float *hi, const ClipPlane *planes, int count)
{
    // With a short tail, test the remainder first so a trivially rejected box
    // can exit without setting up the transpose.
    if (count <= 0)
        return 0;
    while (count & 3) {
        const float *p = planes->coeff;
        float d = p[3] + p[0]*(p[0] >= 0.f ? hi[0] : lo[0])
                       + p[1]*(p[1] >= 0.f ? hi[1] : lo[1])
                       + p[2]*(p[2] >= 0.f ? hi[2] : lo[2]);
        if (d <= 0.f)
            return 1;
        ++planes;
        --count;
    }
    for (; count >= 4; count -= 4, planes += 4) {
        __m128 x = _mm_loadu_ps(planes[0].coeff);
        __m128 y = _mm_loadu_ps(planes[1].coeff);
        __m128 z = _mm_loadu_ps(planes[2].coeff);
        __m128 w = _mm_loadu_ps(planes[3].coeff);
        _MM_TRANSPOSE4_PS(x, y, z, w);
        __m128 d = w + x*Corner(x, lo[0], hi[0]);
        d = d + y*Corner(y, lo[1], hi[1]);
        d = d + z*Corner(z, lo[2], hi[2]);
        if (_mm_movemask_ps(_mm_cmple_ps(d, _mm_setzero_ps())))
            return 1;
    }
    return 0;
}

// P0064. The FX view starts with a 16-byte header. Unlike ClipPlane, each
// subsequent plane occupies exactly 16 bytes, with distance subtracted.
static inline __m128 FxDistance(__m128 x, __m128 y, __m128 z, __m128 w, const float *point)
{
    return x*_mm_set1_ps(point[0]) + y*_mm_set1_ps(point[1]) + z*_mm_set1_ps(point[2]) - w;
}

extern "C" bool sub_141574CB0(const void *view, unsigned count, const float *start, const float *end, float radius)
{
    if (!count)
        return false;
    const float *p = (const float *)((const char *)view + 16);
    float cutoff = -radius;
    while (count & 3) {
        float a = start[1]*p[1] + start[0]*p[0] + start[2]*p[2] - p[3];
        if (!(a > cutoff)) {
            float b = end[0]*p[0] + end[1]*p[1] + end[2]*p[2] - p[3];
            if (!(b > cutoff))
                return true;
        }
        --count;
        p += 4;
    }
    for (; count; count -= 4, p += 16) {
        __m128 x = _mm_loadu_ps(p), y = _mm_loadu_ps(p+4);
        __m128 z = _mm_loadu_ps(p+8), w = _mm_loadu_ps(p+12);
        _MM_TRANSPOSE4_PS(x, y, z, w);
        __m128 limit = _mm_set1_ps(cutoff);
        __m128 outside = _mm_cmpngt_ps(FxDistance(x, y, z, w, start), limit);
        if (!_mm_movemask_ps(outside))
            continue;
        __m128 other = _mm_cmpngt_ps(FxDistance(x, y, z, w, end), limit);
        if (_mm_movemask_ps(_mm_and_ps(outside, other)))
            return true;
    }
    return false;
}
