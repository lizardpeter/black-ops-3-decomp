// P0065. Store physics queue, 1424AC650. SSE2 across XYZ, sequential across entries.
#include "forces.h"
#include <emmintrin.h>

static inline __m128 ReadXYZ(const float *p)
{
    __m128 xy = _mm_castsi128_ps(_mm_loadl_epi64((const __m128i *)p));
    return _mm_movelh_ps(xy, _mm_load_ss(p+2));
}

static inline void WriteXYZ(float *p, __m128 v)
{
    _mm_storel_epi64((__m128i *)p, _mm_castps_si128(v));
    _mm_store_ss(p+2, _mm_shuffle_ps(v, v, _MM_SHUFFLE(2,2,2,2)));
}

static inline __m128 YZX(__m128 v)
{
    return _mm_shuffle_ps(v, v, _MM_SHUFFLE(3,0,2,1));
}

extern "C" void sub_1424AC650()
{
    const int count = data_149380304;
    const ForceEntry *entries = data_1493C0630;
    ForceBody *active = nullptr;
    __m128 position = _mm_setzero_ps(), linear = _mm_setzero_ps(), angular = _mm_setzero_ps();
    // Keep one running result. Resolve each handle once and flush on a body
    // change without sorting the queue or changing the order of additions.
    for (int i = 0; i < count; ++i) {
        ForceBody *body = entries[i].handle->body;
        if (body != active) {
            if (active) {
                WriteXYZ(active->linear, linear);
                WriteXYZ(active->angular, angular);
            }
            active = body;
            if (active) {
                position = ReadXYZ(active->position);
                linear = ReadXYZ(active->linear);
                angular = ReadXYZ(active->angular);
            }
        }
        if (!active)
            continue;
        // Two overlapping loads cover the six adjacent floats without crossing
        // an entry boundary. Only XYZ enters a stored result.
        const char *entry = reinterpret_cast<const char *>(entries+i);
        __m128 point;
        __m128i tail;
        __builtin_memcpy(&point, entry+8, 16);
        __builtin_memcpy(&tail, entry+16, 16);
        __m128 f = _mm_castsi128_ps(_mm_srli_si128(tail, 4));
        __m128 r = point - position;
        linear = f + linear;
        angular = YZX(r*YZX(f) - YZX(r)*f) + angular;
    }
    if (active) {
        WriteXYZ(active->linear, linear);
        WriteXYZ(active->angular, angular);
    }
    data_149380304 = 0;
}
