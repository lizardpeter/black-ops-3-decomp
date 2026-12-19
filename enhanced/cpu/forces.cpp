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
    for (int i = 0; i < count; ++i) {
        ForceBody *body = entries[i].handle->body;
        if (!body)
            continue;
        __m128 position = ReadXYZ(body->position);
        __m128 linear = ReadXYZ(body->linear);
        __m128 angular = ReadXYZ(body->angular);
        // Retain only consecutive contributions to the same body. Reordering
        // even two additions would change rounding for some contact sequences.
        for (;;) {
            __m128 f = ReadXYZ(entries[i].force);
            __m128 r = ReadXYZ(entries[i].point) - position;
            linear = f + linear;
            angular = YZX(r*YZX(f) - YZX(r)*f) + angular;
            if (i+1 == count || entries[i+1].handle->body != body)
                break;
            ++i;
        }
        WriteXYZ(body->linear, linear);
        WriteXYZ(body->angular, angular);
    }
    data_149380304 = 0;
}
