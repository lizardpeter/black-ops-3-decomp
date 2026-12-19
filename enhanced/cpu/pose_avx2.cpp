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

// Three or fewer skipped lanes. Avoid requiring POPCNT on the baseline path.
static inline bool Dense(unsigned bits)
{
    unsigned pairs = bits - ((bits >> 1) & 0x55u);
    unsigned quads = (pairs & 0x33u) + ((pairs >> 2) & 0x33u);
    return ((quads + (quads >> 4)) & 15u) <= 3;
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
        if (Dense(bits)) {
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
        // No packing for sparse groups. Keep forward order without a loop-carried bit scan.
        for (int j = 0; j < 8; ++j)
            if (!(bits & (128u >> j)))
                BlendOne(weight, src[i+j], dst[i+j]);
    }
}

// P0063. A full sqrt and division are observable here. Do not substitute the
// reciprocal approximation used by BlendEight, or cancel root against inv.
static inline void AddEight(float weight, V *d, V *s)
{
    Transpose(d);
    Transpose(s);
    V one = _mm256_set1_ps(1.f), factor = _mm256_set1_ps(weight);
    V len = s[0]*s[0] + s[1]*s[1] + s[2]*s[2] + s[3]*s[3];
    V valid = _mm256_cmp_ps(len, _mm256_setzero_ps(), _CMP_NEQ_UQ);
    V root = _mm256_sqrt_ps(_mm256_blendv_ps(one, len, valid));
    V inv = one/root, scale = root*factor;
    V a = (s[0]*inv)*scale, b = (s[1]*inv)*scale, c = (s[2]*inv)*scale;
    V t = (s[3]*inv)*scale + (one - scale);
    V x = d[0], y = d[1], z = d[2], w = d[3];
    d[0] = _mm256_blendv_ps(x, t*x + a*w + y*c - z*b, valid);
    d[1] = _mm256_blendv_ps(y, w*b - x*c + y*t + a*z, valid);
    d[2] = _mm256_blendv_ps(z, x*b + w*c - a*y + z*t, valid);
    d[3] = _mm256_blendv_ps(w, w*t - x*a - y*b - z*c, valid);
    s[0] = _mm256_blendv_ps(s[0], a, valid);
    s[1] = _mm256_blendv_ps(s[1], b, valid);
    s[2] = _mm256_blendv_ps(s[2], c, valid);
    s[3] = _mm256_blendv_ps(s[3], t, valid);
    for (int j = 4; j < 7; ++j)
        d[j] += factor*s[j];
    Transpose(d);
    Transpose(s);
}

template<bool masked>
static inline void AddBlock(float weight, PoseRecord *base, PoseRecord *delta, unsigned bits)
{
    V s[8], d[8];
    for (int j = 0; j < 8; ++j) {
        bool ignored = masked && (bits & (128u >> j));
        d[j] = ignored ? _mm256_setzero_ps() : _mm256_loadu_ps(base[j].v);
        s[j] = ignored ? _mm256_setzero_ps() : _mm256_loadu_ps(delta[j].v);
    }
    AddEight(weight, d, s);
    for (int j = 0; j < 8; ++j) {
        if (masked && (bits & (128u >> j)))
            continue;
        _mm256_storeu_ps(base[j].v, d[j]);
        _mm_storeu_ps(delta[j].v, _mm256_castps256_ps128(s[j]));
    }
}

void AddGroups8(int count, const unsigned *skip, float weight, PoseRecord *base, PoseRecord *delta)
{
    for (int i = 0; i < count; i += 8) {
        unsigned bits = skip ? (skip[i/32] >> (24 - i%32)) & 255u : 0;
        if (bits == 255)
            continue;
        if (!bits)
            AddBlock<false>(weight, base+i, delta+i, bits);
        else if (Dense(bits))
            AddBlock<true>(weight, base+i, delta+i, bits);
        else
            for (int j = 0; j < 8; ++j)
                if (!(bits & (128u >> j)))
                    AddOne(weight, base[i+j], delta[i+j]);
    }
}
