// P0061. Only this translation unit is compiled with -mavx2.
#include "pose.h"
#include <immintrin.h>

using V = __m256;

static inline void Transpose(V *a)
{
    V b[8], c[8];
    for (int i = 0; i < 8; i += 2) {
        b[i]   = _mm256_unpacklo_ps(a[i], a[i+1]);
        b[i+1] = _mm256_unpackhi_ps(a[i], a[i+1]);
    }
    for (int i = 0; i < 8; i += 4) {
        for (int j = 0; j < 2; ++j) {
            c[i+j*2]   = _mm256_shuffle_ps(b[i+j], b[i+j+2], 0x44);
            c[i+j*2+1] = _mm256_shuffle_ps(b[i+j], b[i+j+2], 0xee);
        }
    }
    for (int j = 0; j < 4; ++j) {
        a[j]   = _mm256_permute2f128_ps(c[j], c[j+4], 0x20);
        a[j+4] = _mm256_permute2f128_ps(c[j], c[j+4], 0x31);
    }
}

static inline void BlendEight(float weight, V *s, V *d)
{
    Transpose(s);
    Transpose(d);
    V dot = s[0]*d[0] + s[1]*d[1] + s[2]*d[2] + s[3]*d[3];
    V len = s[0]*s[0] + s[1]*s[1] + s[2]*s[2] + s[3]*s[3];
    V x = _mm256_castsi256_ps(_mm256_sub_epi32(_mm256_set1_epi32(0x5f3759df),
                                              _mm256_srai_epi32(_mm256_castps_si256(len), 1)));
    V w = _mm256_set1_ps(weight), z = _mm256_setzero_ps();
    V sign = _mm256_and_ps(_mm256_cmp_ps(dot, z, _CMP_LT_OQ), _mm256_set1_ps(-0.f));
    V k = (_mm256_set1_ps(1.5f) - _mm256_set1_ps(0.5f)*len*x*x)*x*w;
    V mask = _mm256_cmp_ps(len, z, _CMP_NEQ_UQ);
    for (int j = 0; j < 4; ++j)
        d[j] = _mm256_blendv_ps(d[j], d[j] + _mm256_xor_ps(s[j], sign)*k, mask);
    mask = _mm256_cmp_ps(s[7], z, _CMP_NEQ_UQ);
    k = w / _mm256_blendv_ps(_mm256_set1_ps(1.f), s[7], mask);
    for (int j = 4; j < 7; ++j)
        d[j] = _mm256_blendv_ps(d[j], d[j] + s[j]*k, mask);
    d[7] = _mm256_blendv_ps(d[7], d[7] + w, mask);
    Transpose(d);
}

void BlendGroups8(int count, const unsigned *skip, float weight, const PoseRecord *src, PoseRecord *dst)
{
    for (int i = 0; i < count; i += 8) {
        unsigned bits = skip ? (skip[i/32] >> (24 - i%32)) & 255u : 0;
        if (bits == 255)
            continue;
        V s[8], d[8];
        if (!bits) {
            for (int j = 0; j < 8; ++j) {
                s[j] = _mm256_loadu_ps(src[i+j].v);
                d[j] = _mm256_loadu_ps(dst[i+j].v);
            }
            BlendEight(weight, s, d);
            for (int j = 0; j < 8; ++j)
                _mm256_storeu_ps(dst[i+j].v, d[j]);
            continue;
        }
        // Avoid eight scalar blends when just a few lanes are skipped.
        unsigned pairs = bits - ((bits >> 1) & 0x55u);
        unsigned quads = (pairs & 0x33u) + ((pairs >> 2) & 0x33u);
        if (((quads + (quads >> 4)) & 15u) <= 3) {
            for (int j = 0; j < 8; ++j) {
                bool ignored = bits & (128u >> j);
                s[j] = ignored ? _mm256_setzero_ps() : _mm256_loadu_ps(src[i+j].v);
                d[j] = ignored ? _mm256_setzero_ps() : _mm256_loadu_ps(dst[i+j].v);
            }
            BlendEight(weight, s, d);
            for (int j = 0; j < 8; ++j)
                if (!(bits & (128u >> j)))
                    _mm256_storeu_ps(dst[i+j].v, d[j]);
            continue;
        }
        // Iterate only active records. Never touch ignored bones, even for a masked store.
        unsigned live = (~bits & 255u) << 24;
        while (live) {
            int j = __builtin_clz(live);
            BlendOne(weight, src[i+j], dst[i+j]);
            live ^= 0x80000000u >> j;
        }
    }
}
