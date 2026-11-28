/* rd_plain_lane.h: four lanes of 32-bit floats and integers for the plain
 * path's structure-of-arrays loops (rd_plain_eval.c rd_plain_prelit_soa,
 * rd_plain_tri.c rd_plain_tri_words_soa; docs/port/PIPELINES.md, "The plain
 * path"): SSE2 on x86-64, NEON on arm64, plain C on any other host (or with
 * RD_PLAIN_LANE_C defined before the include).
 *
 * Each float operation is the IEEE single-precision one, lane by lane, as
 * the scalar code's: add, subtract, multiply each rounded on its own (the
 * files that include this are built with -ffp-contract=off, so no fused
 * multiply-add is formed), divide the IEEE quotient.  The float compares
 * are ordered (false where a lane is NaN) and give all ones or all zeros a
 * lane, the integer compares are signed.  rdl_cvtt truncates toward zero:
 * only lanes inside the int32 range are defined (the callers select the
 * others away, as vu_ftoi does). */
#ifndef PORT_RENDER_RD_PLAIN_LANE_H
#define PORT_RENDER_RD_PLAIN_LANE_H

#include <stdint.h>
#include <string.h>

#if !defined(RD_PLAIN_LANE_C) && defined(__SSE2__)
#define RD_PLAIN_LANE_SSE2 1
#define RD_PLAIN_LANE_NAME "SSE2"
#include <emmintrin.h>
typedef __m128 RdLf;
typedef __m128i RdLi;
#elif !defined(RD_PLAIN_LANE_C) && defined(__aarch64__) && defined(__ARM_NEON)
#define RD_PLAIN_LANE_NEON 1
#define RD_PLAIN_LANE_NAME "NEON"
#include <arm_neon.h>
typedef float32x4_t RdLf;
typedef int32x4_t RdLi;
#else
#ifndef RD_PLAIN_LANE_C
#define RD_PLAIN_LANE_C 1
#endif
#define RD_PLAIN_LANE_NAME "C"

typedef struct RdLf {
    float v[4];
} RdLf;

typedef struct RdLi {
    int32_t v[4];
} RdLi;
#endif

#if defined(RD_PLAIN_LANE_SSE2)

static inline RdLf rdl_ld(const float *p)
{
    return _mm_loadu_ps(p);
}

static inline void rdl_st(float *p, RdLf a)
{
    _mm_storeu_ps(p, a);
}

static inline RdLi rdl_ldi(const void *p)
{
    return _mm_loadu_si128((const __m128i *)p);
}

static inline void rdl_sti(void *p, RdLi a)
{
    _mm_storeu_si128((__m128i *)p, a);
}

static inline RdLf rdl_dup(float x)
{
    return _mm_set1_ps(x);
}

static inline RdLi rdl_dupi(int32_t x)
{
    return _mm_set1_epi32(x);
}

static inline RdLi rdl_seti(int32_t a, int32_t b, int32_t c, int32_t d)
{
    return _mm_setr_epi32(a, b, c, d);
}

static inline RdLf rdl_add(RdLf a, RdLf b)
{
    return _mm_add_ps(a, b);
}

static inline RdLf rdl_mul(RdLf a, RdLf b)
{
    return _mm_mul_ps(a, b);
}

static inline RdLf rdl_div(RdLf a, RdLf b)
{
    return _mm_div_ps(a, b);
}

static inline RdLi rdl_lt(RdLf a, RdLf b)
{
    return _mm_castps_si128(_mm_cmplt_ps(a, b));
}

static inline RdLi rdl_gt(RdLf a, RdLf b)
{
    return _mm_castps_si128(_mm_cmpgt_ps(a, b));
}

static inline RdLi rdl_ge(RdLf a, RdLf b)
{
    return _mm_castps_si128(_mm_cmpge_ps(a, b));
}

static inline RdLi rdl_and(RdLi a, RdLi b)
{
    return _mm_and_si128(a, b);
}

static inline RdLi rdl_or(RdLi a, RdLi b)
{
    return _mm_or_si128(a, b);
}

static inline RdLi rdl_xor(RdLi a, RdLi b)
{
    return _mm_xor_si128(a, b);
}

/* a & ~b */
static inline RdLi rdl_andn(RdLi a, RdLi b)
{
    return _mm_andnot_si128(b, a);
}

static inline RdLi rdl_eqi(RdLi a, RdLi b)
{
    return _mm_cmpeq_epi32(a, b);
}

static inline RdLi rdl_gti(RdLi a, RdLi b)
{
    return _mm_cmpgt_epi32(a, b);
}

static inline RdLi rdl_asi(RdLf a)
{
    return _mm_castps_si128(a);
}

static inline RdLf rdl_asf(RdLi a)
{
    return _mm_castsi128_ps(a);
}

static inline RdLi rdl_cvtt(RdLf a)
{
    return _mm_cvttps_epi32(a);
}

#define RDL_SRL(a, n) _mm_srli_epi32((a), (n))
#define RDL_SLL(a, n) _mm_slli_epi32((a), (n))

/* bit k the sign of lane k */
static inline unsigned rdl_mask(RdLi a)
{
    return (unsigned)_mm_movemask_ps(_mm_castsi128_ps(a));
}

/* rows a, b, c, d to columns */
static inline void rdl_transpose(RdLf *a, RdLf *b, RdLf *c, RdLf *d)
{
    const __m128 t0 = _mm_unpacklo_ps(*a, *b), t1 = _mm_unpacklo_ps(*c, *d);
    const __m128 t2 = _mm_unpackhi_ps(*a, *b), t3 = _mm_unpackhi_ps(*c, *d);
    *a = _mm_movelh_ps(t0, t1);
    *b = _mm_movehl_ps(t1, t0);
    *c = _mm_movelh_ps(t2, t3);
    *d = _mm_movehl_ps(t3, t2);
}

#elif defined(RD_PLAIN_LANE_NEON)

static inline RdLf rdl_ld(const float *p)
{
    return vld1q_f32(p);
}

static inline void rdl_st(float *p, RdLf a)
{
    vst1q_f32(p, a);
}

static inline RdLi rdl_ldi(const void *p)
{
    return vld1q_s32((const int32_t *)p);
}

static inline void rdl_sti(void *p, RdLi a)
{
    vst1q_s32((int32_t *)p, a);
}

static inline RdLf rdl_dup(float x)
{
    return vdupq_n_f32(x);
}

static inline RdLi rdl_dupi(int32_t x)
{
    return vdupq_n_s32(x);
}

static inline RdLi rdl_seti(int32_t a, int32_t b, int32_t c, int32_t d)
{
    const int32_t v[4] = {a, b, c, d};
    return vld1q_s32(v);
}

static inline RdLf rdl_add(RdLf a, RdLf b)
{
    return vaddq_f32(a, b);
}

static inline RdLf rdl_mul(RdLf a, RdLf b)
{
    return vmulq_f32(a, b);
}

static inline RdLf rdl_div(RdLf a, RdLf b)
{
    return vdivq_f32(a, b);
}

static inline RdLi rdl_lt(RdLf a, RdLf b)
{
    return vreinterpretq_s32_u32(vcltq_f32(a, b));
}

static inline RdLi rdl_gt(RdLf a, RdLf b)
{
    return vreinterpretq_s32_u32(vcgtq_f32(a, b));
}

static inline RdLi rdl_ge(RdLf a, RdLf b)
{
    return vreinterpretq_s32_u32(vcgeq_f32(a, b));
}

static inline RdLi rdl_and(RdLi a, RdLi b)
{
    return vandq_s32(a, b);
}

static inline RdLi rdl_or(RdLi a, RdLi b)
{
    return vorrq_s32(a, b);
}

static inline RdLi rdl_xor(RdLi a, RdLi b)
{
    return veorq_s32(a, b);
}

static inline RdLi rdl_andn(RdLi a, RdLi b)
{
    return vbicq_s32(a, b);
}

static inline RdLi rdl_eqi(RdLi a, RdLi b)
{
    return vreinterpretq_s32_u32(vceqq_s32(a, b));
}

static inline RdLi rdl_gti(RdLi a, RdLi b)
{
    return vreinterpretq_s32_u32(vcgtq_s32(a, b));
}

static inline RdLi rdl_asi(RdLf a)
{
    return vreinterpretq_s32_f32(a);
}

static inline RdLf rdl_asf(RdLi a)
{
    return vreinterpretq_f32_s32(a);
}

static inline RdLi rdl_cvtt(RdLf a)
{
    return vcvtq_s32_f32(a);
}

#define RDL_SRL(a, n) vreinterpretq_s32_u32(vshrq_n_u32(vreinterpretq_u32_s32(a), (n)))
#define RDL_SLL(a, n) vshlq_n_s32((a), (n))

static inline unsigned rdl_mask(RdLi a)
{
    const int32_t sh[4] = {0, 1, 2, 3};
    const uint32x4_t s = vshrq_n_u32(vreinterpretq_u32_s32(a), 31);
    return (unsigned)vaddvq_u32(vshlq_u32(s, vld1q_s32(sh)));
}

static inline void rdl_transpose(RdLf *a, RdLf *b, RdLf *c, RdLf *d)
{
    const float32x4x2_t ab = vtrnq_f32(*a, *b), cd = vtrnq_f32(*c, *d);
    *a = vcombine_f32(vget_low_f32(ab.val[0]), vget_low_f32(cd.val[0]));
    *b = vcombine_f32(vget_low_f32(ab.val[1]), vget_low_f32(cd.val[1]));
    *c = vcombine_f32(vget_high_f32(ab.val[0]), vget_high_f32(cd.val[0]));
    *d = vcombine_f32(vget_high_f32(ab.val[1]), vget_high_f32(cd.val[1]));
}

#else /* RD_PLAIN_LANE_C */

#define RDL_EACH(i) for (int i = 0; i < 4; i++)

static inline RdLf rdl_ld(const float *p)
{
    RdLf r;
    memcpy(r.v, p, 16);
    return r;
}

static inline void rdl_st(float *p, RdLf a)
{
    memcpy(p, a.v, 16);
}

static inline RdLi rdl_ldi(const void *p)
{
    RdLi r;
    memcpy(r.v, p, 16);
    return r;
}

static inline void rdl_sti(void *p, RdLi a)
{
    memcpy(p, a.v, 16);
}

static inline RdLf rdl_dup(float x)
{
    const RdLf r = {{x, x, x, x}};
    return r;
}

static inline RdLi rdl_dupi(int32_t x)
{
    const RdLi r = {{x, x, x, x}};
    return r;
}

static inline RdLi rdl_seti(int32_t a, int32_t b, int32_t c, int32_t d)
{
    const RdLi r = {{a, b, c, d}};
    return r;
}

static inline RdLf rdl_add(RdLf a, RdLf b)
{
    RDL_EACH(i) a.v[i] = a.v[i] + b.v[i];
    return a;
}

static inline RdLf rdl_mul(RdLf a, RdLf b)
{
    RDL_EACH(i) a.v[i] = a.v[i] * b.v[i];
    return a;
}

static inline RdLf rdl_div(RdLf a, RdLf b)
{
    RDL_EACH(i) a.v[i] = a.v[i] / b.v[i];
    return a;
}

static inline RdLi rdl_lt(RdLf a, RdLf b)
{
    RdLi r;
    RDL_EACH(i) r.v[i] = a.v[i] < b.v[i] ? -1 : 0;
    return r;
}

static inline RdLi rdl_gt(RdLf a, RdLf b)
{
    RdLi r;
    RDL_EACH(i) r.v[i] = a.v[i] > b.v[i] ? -1 : 0;
    return r;
}

static inline RdLi rdl_ge(RdLf a, RdLf b)
{
    RdLi r;
    RDL_EACH(i) r.v[i] = a.v[i] >= b.v[i] ? -1 : 0;
    return r;
}

static inline RdLi rdl_and(RdLi a, RdLi b)
{
    RDL_EACH(i) a.v[i] &= b.v[i];
    return a;
}

static inline RdLi rdl_or(RdLi a, RdLi b)
{
    RDL_EACH(i) a.v[i] |= b.v[i];
    return a;
}

static inline RdLi rdl_xor(RdLi a, RdLi b)
{
    RDL_EACH(i) a.v[i] ^= b.v[i];
    return a;
}

static inline RdLi rdl_andn(RdLi a, RdLi b)
{
    RDL_EACH(i) a.v[i] &= ~b.v[i];
    return a;
}

static inline RdLi rdl_eqi(RdLi a, RdLi b)
{
    RDL_EACH(i) a.v[i] = a.v[i] == b.v[i] ? -1 : 0;
    return a;
}

static inline RdLi rdl_gti(RdLi a, RdLi b)
{
    RDL_EACH(i) a.v[i] = a.v[i] > b.v[i] ? -1 : 0;
    return a;
}

static inline RdLi rdl_asi(RdLf a)
{
    RdLi r;
    memcpy(r.v, a.v, 16);
    return r;
}

static inline RdLf rdl_asf(RdLi a)
{
    RdLf r;
    memcpy(r.v, a.v, 16);
    return r;
}

static inline RdLi rdl_cvtt(RdLf a)
{
    RdLi r;
    RDL_EACH(i)
    r.v[i] = a.v[i] > -2147483904.0f && a.v[i] < 2147483648.0f ? (int32_t)a.v[i] : INT32_MIN;
    return r;
}

static inline RdLi rdl_srl_c(RdLi a, int n)
{
    RDL_EACH(i) a.v[i] = (int32_t)((uint32_t)a.v[i] >> n);
    return a;
}

static inline RdLi rdl_sll_c(RdLi a, int n)
{
    RDL_EACH(i) a.v[i] = (int32_t)((uint32_t)a.v[i] << n);
    return a;
}

#define RDL_SRL(a, n) rdl_srl_c((a), (n))
#define RDL_SLL(a, n) rdl_sll_c((a), (n))

static inline unsigned rdl_mask(RdLi a)
{
    unsigned m = 0;
    RDL_EACH(i) m |= a.v[i] < 0 ? 1u << i : 0u;
    return m;
}

static inline void rdl_transpose(RdLf *a, RdLf *b, RdLf *c, RdLf *d)
{
    RdLf *r[4] = {a, b, c, d};
    float m[4][4];
    RDL_EACH(i) memcpy(m[i], r[i]->v, 16);
    RDL_EACH(i)
    {
        for (int k = 0; k < 4; k++) {
            r[i]->v[k] = m[k][i];
        }
    }
}

#undef RDL_EACH

#endif

/* the lanes' common forms */
static inline RdLf rdl_sub(RdLf a, RdLf b)
{
#if defined(RD_PLAIN_LANE_SSE2)
    return _mm_sub_ps(a, b);
#elif defined(RD_PLAIN_LANE_NEON)
    return vsubq_f32(a, b);
#else
    for (int i = 0; i < 4; i++) {
        a.v[i] = a.v[i] - b.v[i];
    }
    return a;
#endif
}

/* m ? a : b, lane by lane (m all ones or zeros) */
static inline RdLi rdl_sel(RdLi m, RdLi a, RdLi b)
{
#if defined(RD_PLAIN_LANE_NEON)
    return vbslq_s32(vreinterpretq_u32_s32(m), a, b);
#else
    return rdl_or(rdl_and(m, a), rdl_andn(b, m));
#endif
}

/* vu_ftoi: truncation toward zero; at or above 2^31 0x7FFFFFFF; below
   -2^31 and NaN 0x80000000.  SSE2's conversion gives 0x80000000 for every
   lane outside the range and for NaN, so the lanes at or above 2^31 are
   turned to 0x7FFFFFFF; NEON's saturates (0x7FFFFFFF above, 0x80000000
   below) but gives 0 for NaN, so the lanes not at or above -2^31 take
   0x80000000 */
static inline RdLi rdl_ftoi(RdLf x)
{
#if defined(RD_PLAIN_LANE_SSE2)
    return rdl_xor(rdl_cvtt(x), rdl_ge(x, rdl_dup(2147483648.0f)));
#elif defined(RD_PLAIN_LANE_NEON)
    return rdl_sel(rdl_ge(x, rdl_dup(-2147483648.0f)), rdl_cvtt(x), rdl_dupi(INT32_MIN));
#else
    RdLi r;
    for (int i = 0; i < 4; i++) {
        const float v = x.v[i];
        r.v[i] = v >= 2147483648.0f ? INT32_MAX : !(v >= -2147483648.0f) ? INT32_MIN : (int32_t)v;
    }
    return r;
#endif
}

/* a < b unsigned */
static inline RdLi rdl_ltu(RdLi a, RdLi b)
{
    const RdLi bias = rdl_dupi(INT32_MIN);
    return rdl_gti(rdl_xor(b, bias), rdl_xor(a, bias));
}

/* a != 0: all ones */
static inline RdLi rdl_nz(RdLi a)
{
    return rdl_xor(rdl_eqi(a, rdl_dupi(0)), rdl_dupi(-1));
}

/* m ? bits : 0 */
static inline RdLi rdl_bits(RdLi m, int32_t bits)
{
    return rdl_and(m, rdl_dupi(bits));
}

#endif /* PORT_RENDER_RD_PLAIN_LANE_H */
