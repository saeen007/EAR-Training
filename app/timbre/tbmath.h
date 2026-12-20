/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * Small, libm-free math for the audio path. Everything here is inline, so it
 * lands in whichever section its caller uses (RAM code for the renderer). */
#ifndef TIMBRE_MATH_H
#define TIMBRE_MATH_H
#include <stdint.h>
#ifdef TB_INLINE_OFF
#define TB_INLINE static __attribute__((noinline))
#else
#define TB_INLINE static inline __attribute__((always_inline))
#endif
#define TB_SR 44100.0f
#define TB_PI 3.14159265f

TB_INLINE float tb_clamp(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
TB_INLINE float tb_abs(float x) { return x < 0 ? -x : x; }
/* Integer <-> float without the compiler's conversion instructions. V04's
 * tests on the FM-1 crashed whenever a negative value was converted, so
 * these build the float from its bit pattern instead: 2^23 + 2^22 has a
 * unit mantissa step, so adding an integer to its bits adds that integer.
 * Valid for |x| < 2^22. */
/* DIVISION RULE: the FM-1's FPU resets the chip on a float division by zero,
 * and the compiler may compute a division before the test that guards it.
 * Every divisor must be nonzero on every path, even one that looks unused. */
/* Float equality and NaN tests without == or != on floats: the Linux JieLi
 * compiler turns those into runtime-library calls that crash the FM-1. */
TB_INLINE int tb_nonzero(float x)  /* integer test on the bits: the optimiser can't merge it back */
{
    union { float f; uint32_t i; } u = { x };
    return (u.i & 0x7fffffffu) != 0;
}
TB_INLINE int tb_isnan(float x)
{
    union { float f; uint32_t i; } u = { x };
    return (u.i & 0x7fffffffu) > 0x7f800000u;
}
#define TB_MAGIC 12582912.0f  /* 1.5 * 2^23, bits 0x4B400000 */
/* 1/x with multiplications only (V13 tests: the FM-1 resets on a float
 * division by zero, and the compiler computes divisions on paths that never
 * run, so TIMBRE never uses the divide instruction with a variable divisor).
 * Bit-trick estimate + 3 Newton steps: relative error < 1e-7.
 * |x| below 1e-30 gives +-1e30 instead of infinity; never traps. */
TB_INLINE float tb_recip(float x)
{
    union { float f; uint32_t i; } a = { x }, y;
    uint32_t sign = a.i & 0x80000000u, mag = a.i & 0x7fffffffu;
    if (mag < 0x0da24260u) mag = 0x0da24260u;      /* 1e-30 */
    if (mag > 0x7149f2cau) mag = 0x7149f2cau;      /* 1e30 */
    a.i = mag;
    y.i = 0x7ef311c7u - mag;
    float r = y.f, v = a.f;
    r = r * (2.0f - v * r);
    r = r * (2.0f - v * r);
    r = r * (2.0f - v * r);
    y.f = r; y.i |= sign;
    return y.f;
}
#define TB_DIV(a, b) ((a) * tb_recip(b))
/* The same as a real function, for code that isn't per-sample: one copy
 * instead of an inlined one at every call (flash is tight). In synth.c. */
float tb_recip_f(float x);
TB_INLINE float tb_i2f(int32_t x)
{
    union { float f; int32_t i; } u;
    u.i = 0x4B400000 + x;
    return u.f - TB_MAGIC;
}
TB_INLINE int32_t tb_f2i_round(float x)
{
    union { float f; int32_t i; } u;
    u.f = x + TB_MAGIC;
    return u.i - 0x4B400000;
}
TB_INLINE int tb_floor(float x)
{
    int32_t i = tb_f2i_round(x);
    return tb_i2f(i) > x ? i - 1 : i;
}
/* 2^x, about 1e-5 relative error over the useful range. */
TB_INLINE float tb_exp2(float x)
{
    x = tb_clamp(x, -60.0f, 60.0f);
    int i = tb_floor(x);
    float f = x - tb_i2f(i);
    float p = 1.0f + f * (0.69314718f + f * (0.24022651f + f * (0.05550411f + f * (0.00961813f + f * 0.00133336f))));
    union { float f; int32_t i; } u = { p };
    u.i = (int32_t)((uint32_t)u.i + ((uint32_t)i << 23)); /* no signed shift */
    return u.f;
}
TB_INLINE float tb_exp(float x) { return tb_exp2(x * 1.44269504f); }
/* log2 for positive x, about 1e-4 absolute error */
TB_INLINE float tb_log2(float x)
{
    union { float f; int32_t i; } u = { x };
    float e = tb_i2f(((u.i >> 23) & 255) - 127);
    u.i = (u.i & 0x007fffff) | 0x3f800000; /* mantissa in [1,2) */
    float m = u.f;
    /* ln(m) on [1,2), scaled to log2 */
    return e + 1.44269504f * (-1.7417939f + (2.8212026f + (-1.4699568f + (0.44717955f - 0.056570851f * m) * m) * m) * m);
}
TB_INLINE float tb_tanh(float x)
{
    x = tb_clamp(x, -3.0f, 3.0f);
    float x2 = x * x;
    return x * (27.0f + x2) * tb_recip(27.0f + 9.0f * x2);
}
/* sine of 2*pi*phase, phase in [0,1). Parabolic approximation with one
 * refinement step: under 0.1% error, cheap and table-free. */
TB_INLINE float tb_sin1(float phase)
{
    float x = phase < 0.5f ? phase : phase - 1.0f; /* -0.5..0.5 */
    float y = 8.0f * x - 16.0f * x * tb_abs(x);    /* -1..1 */
    return y + 0.225f * (y * tb_abs(y) - y);
}
/* tan(x) for 0 <= x < 1.35 (Pade) */
TB_INLINE float tb_tan(float x)
{
    float x2 = x * x;
    return x * (15.0f - x2) * tb_recip(15.0f - 6.0f * x2);
}

/* ---- Pot curves (shared by the engine, the display and the matcher) ---- */
TB_INLINE float tb_cutoff_hz(unsigned v) { return 20.0f * tb_exp2(tb_i2f((int32_t)v) * 0.07847f); }   /* 20 Hz .. 20 kHz */
TB_INLINE float tb_env_seconds(unsigned v) { return 0.001f * tb_exp2(tb_i2f((int32_t)v) * 0.104628f); } /* 1 ms .. 10 s */
TB_INLINE float tb_lfo_hz(unsigned v) { return 0.05f * tb_exp2(tb_i2f((int32_t)v) * 0.072668f); }     /* 0.05 .. 30 Hz */
TB_INLINE float tb_glide_seconds(unsigned v) { return 0.005f * tb_exp2(tb_i2f((int32_t)v) * 0.068062f); } /* 5 ms .. 2 s */
TB_INLINE float tb_delay_seconds(unsigned v) { return 0.02f * tb_exp2(tb_i2f((int32_t)v) * 0.033143f); }  /* 20 .. 370 ms */
TB_INLINE float tb_pw(unsigned v) { return tb_clamp(0.5f + (tb_i2f((int32_t)v) - 64.0f) * (0.45f / 63.0f), 0.05f, 0.95f); }
TB_INLINE float tb_unit(unsigned v) { return tb_i2f((int32_t)v) * (1.0f / 127.0f); }
TB_INLINE float tb_bipolar(unsigned v) { return tb_clamp((tb_i2f((int32_t)v) - 64.0f) * (1.0f / 63.0f), -1.0f, 1.0f); }
#endif
