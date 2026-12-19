#include "pose.h"
#include "forces.h"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <random>

static std::mt19937 rng(117);
static float number() { return std::uniform_real_distribution<float>(-1.f, 1.f)(rng); }
struct Mask {
    unsigned pad[0x18030 / 4];
    unsigned skip[8];
};

static __attribute__((noinline)) void Reference(int n, const void *ctx, float weight,
                                              const PoseRecord *src, PoseRecord *dst)
{
    const Mask *m = static_cast<const Mask *>(ctx);
    for (int i = 0; i < n; ++i)
        if (!m || !(m->skip[i/32] & (0x80000000u >> (i%32))))
            BlendOne(weight, src[i], dst[i]);
}

static __attribute__((noinline)) int Box(const float *lo, const float *hi, const ClipPlane *p, int n)
{
    for (int i = 0; i < n; ++i) {
        const float *a = p[i].coeff;
        float d = a[3] + a[0]*(a[0] < 0 ? lo[0] : hi[0])
                       + a[1]*(a[1] < 0 ? lo[1] : hi[1])
                       + a[2]*(a[2] < 0 ? lo[2] : hi[2]);
        if (d <= 0.f)
            return 1;
    }
    return 0;
}

static __attribute__((noinline)) void AddReference(PoseRecord *base, PoseRecord *delta, float weight,
                                                 int n, const void *ctx)
{
    const Mask *m = static_cast<const Mask *>(ctx);
    for (int i = 0; i < n; ++i)
        if (!m || !(m->skip[i/32] & (0x80000000u >> (i%32))))
            AddOne(weight, base[i], delta[i]);
}

static __attribute__((noinline)) bool Segment(const void *view, unsigned count, const float *a,
                                             const float *b, float radius)
{
    const float *p = static_cast<const float *>(view) + 4;
    for (unsigned i = 0; i < count; ++i, p += 4) {
        auto outside = [&](const float *v) {
            return !(v[0]*p[0] + v[1]*p[1] + v[2]*p[2] - p[3] > -radius);
        };
        if (outside(a) && outside(b))
            return true;
    }
    return false;
}

static void CheckLayersAndSegments()
{
    Mask m = {};
    PoseRecord a[522], b[522];
    for (int pass = 0; pass < 6000; ++pass) {
        int n = pass%258 - 1;
        int dst = 2, delta = pass%5 < 3 ? 263 : pass%3+1;
        for (auto &rec : a) {
            for (float &x : rec.v) x = number();
            if (rng()%7 == 0) std::memset(rec.v, 0, 16);
        }
        for (unsigned &word : m.skip)
            word = pass%7 == 0 ? ~0u : pass%7 == 1 ? 0u : rng();
        std::memcpy(b, a, sizeof a);
        float w = pass%17 == 0 ? 0.f : number();
        bool masked = pass%4 != 0;
        AddReference(a+dst, a+delta, w, n, masked ? &m : nullptr);
        if (masked) sub_1424073B0(b+dst, b+delta, w, n, &m);
        else sub_1424076D0(b+dst, b+delta, w, n);
        assert(!std::memcmp(a, b, sizeof a));
    }
    sub_1424073B0(nullptr, nullptr, 0, -1, nullptr);
    sub_1424076D0(nullptr, nullptr, 0, 0);
    assert(!sub_141574CB0(nullptr, 0, nullptr, nullptr, 0));
    for (unsigned pass = 0; pass < 16000; ++pass) {
        unsigned n = pass%17;
        float view[4+16*4], a[] = {number(),number(),number()}, b[] = {number(),number(),number()};
        for (float &f : view) f = number();
        float radius = number();
        if (pass%5 == 0 && n) {
            for (unsigned j = 0; j < n; ++j) {
                float *p = view+4+4*j;
                p[0] = 1.f;
                p[1] = p[2] = 0.f;
                p[3] = j == n-1 ? 1.f : -2.f;
            }
            a[0] = b[0] = .5f;
            radius = .5f;
        }
        assert(Segment(view, n, a, b, radius) == sub_141574CB0(view, n, a, b, radius));
    }
}

static void Check()
{
    Mask m = {};
    PoseRecord a[266], b[266];
    for (int pass = 0; pass < 6000; ++pass) {
        int n = pass % 258 - 1;
        int src = 1, dst = 1;
        if (pass % 5 == 0) ++src;
        if (pass % 5 == 1) ++dst;
        if (pass % 5 >= 3) dst = 133;
        if (dst == 133) n = std::min(n, 131);
        for (auto &rec : a) {
            for (auto &x : rec.v) x = number();
            if (rng()%13 == 0) std::memset(rec.v, 0, 16);
            if (rng()%11 == 0) rec.v[7] = -0.f;
        }
        for (auto &word : m.skip)
            word = pass%7 == 0 ? ~0u : pass%7 == 1 ? 0u : rng();
        std::memcpy(b, a, sizeof a);
        float w = number();
        bool masked = pass%3 != 0;
        Reference(n, masked ? &m : nullptr, w, a+src, a+dst);
        (masked ? sub_142406ED0 : sub_142407170)(n, &m, w, b+src, b+dst);
        assert(!std::memcmp(a, b, sizeof a));
    }
    sub_142406ED0(0, nullptr, 1, nullptr, nullptr);
    sub_142407170(-1, nullptr, 1, nullptr, nullptr);
    assert(!sub_141D81490(nullptr, nullptr, nullptr, -1));
    float lo[] = {-1,-2,-3}, hi[] = {4,5,6};
    ClipPlane planes[32];
    for (int pass = 0; pass < 16000; ++pass) {
        int count = pass%33;
        for (int i = 0; i < count; ++i) {
            auto &p = planes[i];
            p = {{number(), number(), number(), 9.f*number()}, (unsigned)rng()};
            if (pass%4 == 0)
                p = {{1, 0, -0.f, i == count-1 ? -4.f : 0.f}, 42};
        }
        assert(Box(lo, hi, planes, count) == sub_141D81490(lo, hi, planes, count));
    }
}

template<class F> static double Time(F run)
{
    double t[11];
    for (double &ns : t) {
        auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < 12000; ++i) {
            run(i);
            asm volatile("" ::: "memory");
        }
        ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now()-start).count()/12000;
    }
    std::sort(t, t+11);
    return t[5];
}

static void Benchmark()
{
    Mask m = {};
    PoseRecord s[128], a[128] = {}, b[128] = {};
    for (auto &r : s)
        for (float &x : r.v) x = number();
    for (unsigned pct : {0u, 10u, 25u, 50u, 75u, 90u}) {
        std::memset(m.skip, 0, sizeof m.skip);
        for (int i = 0; i < 128; ++i)
            if (rng()%100 < pct) m.skip[i/32] |= 0x80000000u >> (i%32);
        double ref = Time([&](int){ Reference(128, &m, .5f, s, a); });
        double opt = Time([&](int){ sub_142406ED0(128, &m, .5f, s, b); });
        assert(!std::memcmp(a, b, sizeof a));
        std::printf("128 records, %u%% skip probability: %.1f -> %.1f ns (%.2fx)\n", pct, ref, opt, ref/opt);
    }
    ClipPlane p[6] = {{{1,0,1,0},0},{{-1,0,1,0},0},{{0,1,1,0},0},{{0,-1,1,0},0},
                      {{0,0,1,-1},0},{{0,0,-1,100},0}};
    float bounds[1024][6];
    for (float extent : {25.f, 90.f, -120.f}) {
        for (auto &box : bounds) {
            for (int j = 0; j < 3; ++j) {
                float v = j == 2 ? 50.f + 10.f*number() : extent > 0 ? extent*number() : extent;
                box[j] = v-1;
                box[j+3] = v+1;
            }
        }
        int sum = 0;
        auto run = [&](auto fn) {
            return Time([&](int i){ auto box = bounds[i%1024]; sum += fn(box, box+3, p, 6); });
        };
        double ref = run(Box), opt = run(sub_141D81490);
        std::printf("6 planes, %.0f%% rejected: %.2f -> %.2f ns (%.2fx)\n",
                    100.*sum/(2*11*12000), ref, opt, ref/opt);
    }
}

static void BenchmarkLayersAndSegments()
{
    Mask m = {};
    PoseRecord original[256], a[256], b[256];
    for (auto &r : original)
        for (float &x : r.v) x = number();
    for (unsigned pct : {0u, 25u, 50u, 75u}) {
        std::memset(m.skip, 0, sizeof m.skip);
        for (int i = 0; i < 128; ++i)
            if (rng()%100 < pct) m.skip[i/32] |= 0x80000000u >> (i%32);
        // Both inputs change. Charge the same reset cost to both measurements.
        auto run = [&](auto fn, PoseRecord *data) {
            return Time([&](int){
                std::memcpy(data, original, sizeof original);
                fn(data, data+128, .625f, 128, &m);
            });
        };
        double ref = run(AddReference, a), opt = run(sub_1424073B0, b);
        assert(!std::memcmp(a, b, sizeof a));
        std::printf("Additive 128, %u%% skip: %.1f -> %.1f ns (%.2fx)\n", pct, ref, opt, ref/opt);
    }
    float view[] = {0,0,0,0, 1,0,1,0, -1,0,1,0, 0,1,1,0, 0,-1,1,0, 0,0,1,1, 0,0,-1,-100};
    float segments[1024][6];
    for (float extent : {25.f, 90.f, -120.f}) {
        for (auto &s : segments)
            for (int j = 0; j < 3; ++j) {
                s[j] = j == 2 ? 50.f : extent < 0 ? extent : extent*number();
                s[j+3] = s[j] + 25.f*number();
            }
        for (unsigned n : {5u, 6u}) {
            int sum = 0;
            auto run = [&](auto fn) {
                return Time([&](int i){ auto s = segments[i%1024]; sum += fn(view, n, s, s+3, 1.f); });
            };
            double ref = run(Segment), opt = run(sub_141574CB0);
            std::printf("Segment %u planes, %.0f%% rejected: %.2f -> %.2f ns (%.2fx)\n",
                        n, 100.*sum/(2*11*12000), ref, opt, ref/opt);
        }
    }
}

int data_149380304;
ForceEntry data_1493C0630[256];

static __attribute__((noinline)) void ForceReference()
{
    for (int i = 0; i < data_149380304; ++i) {
        auto &e = data_1493C0630[i];
        auto b = e.handle->body;
        if (!b)
            continue;
        float x = e.point[0] - b->position[0];
        float y = e.point[1] - b->position[1];
        float z = e.point[2] - b->position[2];
        for (int j = 0; j < 3; ++j)
            b->linear[j] += e.force[j];
        b->angular[0] += y*e.force[2] - z*e.force[1];
        b->angular[1] += z*e.force[0] - x*e.force[2];
        b->angular[2] += x*e.force[1] - y*e.force[0];
    }
    data_149380304 = 0;
}

static void CheckForces(bool bench)
{
    static ForceBody a[128], b[128];
    static ForceHandle handles[256] = {};
    for (int i = 0; i < 256; ++i)
        data_1493C0630[i].handle = handles+i;
    for (int pass = 0; pass < 2000; ++pass) {
        int n = pass%258 - 1;
        for (auto &body : a) {
            std::memset(&body, 0xa5, sizeof body);
            for (float &v : body.position) v = number();
            for (float &v : body.linear) v = number();
            for (float &v : body.angular) v = number();
        }
        std::memcpy(b, a, sizeof a);
        for (int i = 0; i < n; ++i) {
            auto &e = data_1493C0630[i];
            for (float &v : e.point) v = number();
            for (float &v : e.force) v = number();
            unsigned index = pass%3 == 0 ? 0 : pass%3 == 1 ? rng()%128 : (i/4)%128;
            handles[i].body = rng()%11 ? a+index : nullptr;
        }
        data_149380304 = n;
        ForceReference();
        for (int i = 0; i < n; ++i)
            if (handles[i].body)
                handles[i].body = b+(handles[i].body-a);
        data_149380304 = n;
        sub_1424AC650();
        assert(!data_149380304 && !std::memcmp(a, b, sizeof a));
    }
    if (!bench) return;
    for (int bodies : {1, 4, 128}) {
        auto run = [&](auto fn, ForceBody *array) {
            for (int i = 0; i < 128; ++i)
                handles[i].body = array+i%bodies;
            return Time([&](int){ data_149380304 = 128; fn(); });
        };
        double ref = run(ForceReference, a), opt = run(sub_1424AC650, b);
        assert(!std::memcmp(a, b, sizeof a));
        std::printf("Forces 128 entries, body count %d: %.1f -> %.1f ns (%.2fx)\n", bodies, ref, opt, ref/opt);
    }
}

int main(int argc, char **)
{
    Check();
    CheckLayersAndSegments();
    CheckForces(argc > 1);
#ifdef T7_CPU_SCALAR_ONLY
    std::puts("Forced scalar animation passed");
#else
    std::printf("Dispatch passed (host AVX2 = %d)\n", !!__builtin_cpu_supports("avx2"));
#endif
    if (argc > 1) {
        Benchmark();
        BenchmarkLayersAndSegments();
    }
}
