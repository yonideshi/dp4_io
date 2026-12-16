/*
 * dp4_io/internal/simd2.h - selective two-lane SIMD abstraction.
 *
 * Only stereo pairs are vectorised here.  The scalar fallback is a plain
 * two-float struct so that every build has identical interfaces.
 */
#ifndef DP4_IO_INTERNAL_SIMD2_H
#define DP4_IO_INTERNAL_SIMD2_H

#include <stddef.h>

#if defined(DP4_IO_SIMD_SSE)
#include <xmmintrin.h>
#include <emmintrin.h>
#elif defined(DP4_IO_SIMD_NEON)
#include <arm_neon.h>
#endif

#if defined(DP4_IO_SIMD_SSE)

typedef __m128 dp4_io_s2;

static inline dp4_io_s2 dp4_io_s2_zero(void) { return _mm_setzero_ps(); }
static inline dp4_io_s2 dp4_io_s2_broadcast(float x) { return _mm_set1_ps(x); }
static inline dp4_io_s2 dp4_io_s2_set(float a, float b)
{
    return _mm_set_ps(0.0f, 0.0f, b, a);
}
static inline dp4_io_s2 dp4_io_s2_load(const float *p)
{
    return _mm_castsi128_ps(_mm_loadl_epi64((const __m128i *)(const void *)p));
}
static inline void dp4_io_s2_store(float *p, dp4_io_s2 v)
{
    _mm_storel_epi64((__m128i *)(void *)p, _mm_castps_si128(v));
}
static inline dp4_io_s2 dp4_io_s2_add(dp4_io_s2 a, dp4_io_s2 b) { return _mm_add_ps(a, b); }
static inline dp4_io_s2 dp4_io_s2_sub(dp4_io_s2 a, dp4_io_s2 b) { return _mm_sub_ps(a, b); }
static inline dp4_io_s2 dp4_io_s2_mul(dp4_io_s2 a, dp4_io_s2 b) { return _mm_mul_ps(a, b); }
static inline dp4_io_s2 dp4_io_s2_div(dp4_io_s2 a, dp4_io_s2 b) { return _mm_div_ps(a, b); }
static inline dp4_io_s2 dp4_io_s2_min(dp4_io_s2 a, dp4_io_s2 b) { return _mm_min_ps(a, b); }
static inline dp4_io_s2 dp4_io_s2_max(dp4_io_s2 a, dp4_io_s2 b) { return _mm_max_ps(a, b); }
static inline dp4_io_s2 dp4_io_s2_clamp(dp4_io_s2 x, float lo, float hi)
{
    return _mm_min_ps(_mm_max_ps(x, _mm_set1_ps(lo)), _mm_set1_ps(hi));
}
static inline dp4_io_s2 dp4_io_s2_mul_add(dp4_io_s2 a, dp4_io_s2 b, dp4_io_s2 c)
{
    return _mm_add_ps(_mm_mul_ps(a, b), c);
}
/* Choose t where a > b, else f. */
static inline dp4_io_s2 dp4_io_s2_select_gt(dp4_io_s2 a, dp4_io_s2 b, dp4_io_s2 t, dp4_io_s2 f)
{
    __m128 mask = _mm_cmpgt_ps(a, b);
    return _mm_or_ps(_mm_and_ps(mask, t), _mm_andnot_ps(mask, f));
}
static inline float dp4_io_s2_get_lane(dp4_io_s2 v, int lane)
{
    if (lane == 0)
        return _mm_cvtss_f32(v);
    return _mm_cvtss_f32(_mm_shuffle_ps(v, v, _MM_SHUFFLE(1, 1, 1, 1)));
}

#elif defined(DP4_IO_SIMD_NEON)

typedef float32x2_t dp4_io_s2;

static inline dp4_io_s2 dp4_io_s2_zero(void) { return vdup_n_f32(0.0f); }
static inline dp4_io_s2 dp4_io_s2_broadcast(float x) { return vdup_n_f32(x); }
static inline dp4_io_s2 dp4_io_s2_set(float a, float b)
{
    float v[2];
    v[0] = a;
    v[1] = b;
    return vld1_f32(v);
}
static inline dp4_io_s2 dp4_io_s2_load(const float *p) { return vld1_f32(p); }
static inline void dp4_io_s2_store(float *p, dp4_io_s2 v) { vst1_f32(p, v); }
static inline dp4_io_s2 dp4_io_s2_add(dp4_io_s2 a, dp4_io_s2 b) { return vadd_f32(a, b); }
static inline dp4_io_s2 dp4_io_s2_sub(dp4_io_s2 a, dp4_io_s2 b) { return vsub_f32(a, b); }
static inline dp4_io_s2 dp4_io_s2_mul(dp4_io_s2 a, dp4_io_s2 b) { return vmul_f32(a, b); }
#if defined(__aarch64__)
static inline dp4_io_s2 dp4_io_s2_div(dp4_io_s2 a, dp4_io_s2 b) { return vdiv_f32(a, b); }
#else
static inline dp4_io_s2 dp4_io_s2_div(dp4_io_s2 a, dp4_io_s2 b)
{
    /* ARMv7 NEON has no general 2-lane float divide. */
    float av[2], bv[2];
    vst1_f32(av, a);
    vst1_f32(bv, b);
    av[0] = av[0] / bv[0];
    av[1] = av[1] / bv[1];
    return vld1_f32(av);
}
#endif
static inline dp4_io_s2 dp4_io_s2_min(dp4_io_s2 a, dp4_io_s2 b) { return vmin_f32(a, b); }
static inline dp4_io_s2 dp4_io_s2_max(dp4_io_s2 a, dp4_io_s2 b) { return vmax_f32(a, b); }
static inline dp4_io_s2 dp4_io_s2_clamp(dp4_io_s2 x, float lo, float hi)
{
    return vmin_f32(vmax_f32(x, vdup_n_f32(lo)), vdup_n_f32(hi));
}
static inline dp4_io_s2 dp4_io_s2_mul_add(dp4_io_s2 a, dp4_io_s2 b, dp4_io_s2 c)
{
    return vadd_f32(vmul_f32(a, b), c);
}
/* Choose t where a > b, else f. */
static inline dp4_io_s2 dp4_io_s2_select_gt(dp4_io_s2 a, dp4_io_s2 b, dp4_io_s2 t, dp4_io_s2 f)
{
    return vbsl_f32(vcgt_f32(a, b), t, f);
}
static inline float dp4_io_s2_get_lane(dp4_io_s2 v, int lane)
{
    return vget_lane_f32(v, lane);
}

#else

typedef struct {
    float v[2];
} dp4_io_s2;

static inline dp4_io_s2 dp4_io_s2_zero(void)
{
    dp4_io_s2 r = { { 0.0f, 0.0f } };
    return r;
}
static inline dp4_io_s2 dp4_io_s2_broadcast(float x)
{
    dp4_io_s2 r = { { x, x } };
    return r;
}
static inline dp4_io_s2 dp4_io_s2_set(float a, float b)
{
    dp4_io_s2 r = { { a, b } };
    return r;
}
static inline dp4_io_s2 dp4_io_s2_load(const float *p)
{
    dp4_io_s2 r = { { p[0], p[1] } };
    return r;
}
static inline void dp4_io_s2_store(float *p, dp4_io_s2 v)
{
    p[0] = v.v[0];
    p[1] = v.v[1];
}
static inline dp4_io_s2 dp4_io_s2_add(dp4_io_s2 a, dp4_io_s2 b)
{
    dp4_io_s2 r = { { a.v[0] + b.v[0], a.v[1] + b.v[1] } };
    return r;
}
static inline dp4_io_s2 dp4_io_s2_sub(dp4_io_s2 a, dp4_io_s2 b)
{
    dp4_io_s2 r = { { a.v[0] - b.v[0], a.v[1] - b.v[1] } };
    return r;
}
static inline dp4_io_s2 dp4_io_s2_mul(dp4_io_s2 a, dp4_io_s2 b)
{
    dp4_io_s2 r = { { a.v[0] * b.v[0], a.v[1] * b.v[1] } };
    return r;
}
static inline dp4_io_s2 dp4_io_s2_div(dp4_io_s2 a, dp4_io_s2 b)
{
    dp4_io_s2 r = { { a.v[0] / b.v[0], a.v[1] / b.v[1] } };
    return r;
}
static inline dp4_io_s2 dp4_io_s2_min(dp4_io_s2 a, dp4_io_s2 b)
{
    dp4_io_s2 r = { { a.v[0] < b.v[0] ? a.v[0] : b.v[0],
                  a.v[1] < b.v[1] ? a.v[1] : b.v[1] } };
    return r;
}
static inline dp4_io_s2 dp4_io_s2_max(dp4_io_s2 a, dp4_io_s2 b)
{
    dp4_io_s2 r = { { a.v[0] > b.v[0] ? a.v[0] : b.v[0],
                  a.v[1] > b.v[1] ? a.v[1] : b.v[1] } };
    return r;
}
static inline dp4_io_s2 dp4_io_s2_clamp(dp4_io_s2 x, float lo, float hi)
{
    dp4_io_s2 r;
    r.v[0] = x.v[0] < lo ? lo : (x.v[0] > hi ? hi : x.v[0]);
    r.v[1] = x.v[1] < lo ? lo : (x.v[1] > hi ? hi : x.v[1]);
    return r;
}
static inline dp4_io_s2 dp4_io_s2_mul_add(dp4_io_s2 a, dp4_io_s2 b, dp4_io_s2 c)
{
    return dp4_io_s2_add(dp4_io_s2_mul(a, b), c);
}
/* Choose t where a > b, else f. */
static inline dp4_io_s2 dp4_io_s2_select_gt(dp4_io_s2 a, dp4_io_s2 b, dp4_io_s2 t, dp4_io_s2 f)
{
    dp4_io_s2 r;
    r.v[0] = a.v[0] > b.v[0] ? t.v[0] : f.v[0];
    r.v[1] = a.v[1] > b.v[1] ? t.v[1] : f.v[1];
    return r;
}
static inline float dp4_io_s2_get_lane(dp4_io_s2 v, int lane)
{
    return v.v[lane];
}

#endif

static inline dp4_io_s2 dp4_io_s2_from_stereo(const float *l, const float *r,
                                        size_t i)
{
    return dp4_io_s2_set(l[i], r[i]);
}

static inline void dp4_io_s2_store_stereo(float *l, float *r, size_t i,
                                       dp4_io_s2 v)
{
    l[i] = dp4_io_s2_get_lane(v, 0);
    r[i] = dp4_io_s2_get_lane(v, 1);
}

#endif /* DP4_IO_INTERNAL_SIMD2_H */
