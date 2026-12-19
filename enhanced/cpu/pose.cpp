// P0061. Keep this translation unit at the x64 baseline, including dispatch.
#include "pose.h"

static bool HasAvx2()
{
#ifdef T7_CPU_SCALAR_ONLY
    return false;
#else
    // Duplicate first probes on different workers are harmless. No CRT initialization.
    static unsigned cached;
    unsigned value = __atomic_load_n(&cached, __ATOMIC_RELAXED);
    if (value)
        return value == 2;
    unsigned a, b, c, d;
    __asm__ volatile("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(0), "c"(0));
    bool supported = false;
    if (a >= 7) {
        __asm__ volatile("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(1), "c"(0));
        if ((c & 0x1c000000u) == 0x1c000000u) { // XSAVE, OSXSAVE, AVX
            __asm__ volatile("xgetbv" : "=a"(a), "=d"(d) : "c"(0));
            if ((a & 6u) == 6u) {
                __asm__ volatile("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(7), "c"(0));
                supported = (b & 32u) != 0;
            }
        }
    }
    __atomic_store_n(&cached, supported ? 2u : 1u, __ATOMIC_RELAXED);
    return supported;
#endif
}

static void Blend(int n, const unsigned *skip, float weight, const PoseRecord *src, PoseRecord *dst)
{
    int i = 0;
    if (n >= 8 && HasAvx2()) {
        // Partial overlap needs the original forward order, including across group boundaries.
        auto a = (unsigned long long)src, b = (unsigned long long)dst;
        if (a == b || (a > b ? a - b : b - a) >= sizeof(PoseRecord)*(unsigned long long)n) {
            i = n & ~7;
            BlendGroups8(i, skip, weight, src, dst);
        }
    }
    for (; i < n; ++i)
        if (!skip || !(skip[i/32] & (0x80000000u >> (i%32))))
            BlendOne(weight, src[i], dst[i]);
}

extern "C" void sub_142406ED0(int n, const void *context, float weight, const PoseRecord *src, PoseRecord *dst)
{
    if (n > 0)
        Blend(n, (const unsigned *)((const char *)context + 0x18030), weight, src, dst);
}

extern "C" void sub_142407170(int n, const void *, float weight, const PoseRecord *src, PoseRecord *dst)
{
    Blend(n, nullptr, weight, src, dst);
}

// Additive layers have a different ABI and mutate the input rotation. Use the
// scalar order for any overlap, including an in-place operation.
static void AddLayer(PoseRecord *base, PoseRecord *delta, float weight, int n, const unsigned *skip)
{
    int i = 0;
    if (n >= 8 && HasAvx2()) {
        auto a = (unsigned long long)base, b = (unsigned long long)delta;
        if ((a > b ? a - b : b - a) >= sizeof(PoseRecord)*(unsigned long long)n) {
            i = n & ~7;
            AddGroups8(i, skip, weight, base, delta);
        }
    }
    for (; i < n; ++i)
        if (!skip || !(skip[i/32] & (0x80000000u >> (i%32))))
            AddOne(weight, base[i], delta[i]);
}

extern "C" void sub_1424073B0(PoseRecord *base, PoseRecord *delta, float weight, int n, const void *context)
{
    if (n > 0)
        AddLayer(base, delta, weight, n, (const unsigned *)((const char *)context + 0x18030));
}

extern "C" void sub_1424076D0(PoseRecord *base, PoseRecord *delta, float weight, int n)
{
    AddLayer(base, delta, weight, n, nullptr);
}
