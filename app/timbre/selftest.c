/* TIMBRE self test (V14 diagnostics). Runs each float operation the unison
 * code uses, one at a time, in functions the compiler can't inline, fold or
 * reorder (inputs and outputs are volatile). Before each step a flash
 * checkpoint is written, so if the FM-1 resets, the next boot shows which
 * step it was. KNOB 4 right: 170-172 check the tb_recip fix. KNOB 4 left: 201-206 deliberately
 * trigger each kind of float exception, to learn which ones reset the chip. */
#include "selftest.h"
#include "crumb.h"
#include "tbmath.h"

#ifndef FM1_HOST_TEST
#pragma code_seg(".volatile_ram_code")
#endif
#define NI __attribute__((noinline))

static volatile float vin[8] = {1.0f, 0.0f, 261.63f, 0.5f, 44100.0f, 3.0f, 0.125f, 0.25f};
static volatile uint32_t vbits[4] = {0x00010000u /* denormal */, 0x7f800000u /* inf */, 0x0d800000u, 0x71000000u};
static volatile float sink;
static volatile unsigned vu = 1;

static float bits_f(uint32_t b) { union { uint32_t i; float f; } u; u.i = b; return u.f; }

/* V13 found the crash: 1 / tb_i2f(u > 1 ? u - 1 : 1) resets the chip (step
 * 162), because the compiler divides by u - 1 = 0 before choosing. V14 uses
 * tb_recip (multiplications only). These check the fix on the FM-1. */
static float A1[8] __attribute__((aligned(32)));
static NI float r_inv(void) { unsigned u = vu; return tb_recip(tb_i2f((int32_t)(u > 1 ? u - 1 : 1))); }
static NI float r_zero(void) { return tb_recip(vin[1]); }   /* 1/0 without dividing: gives 1e30 */
static NI float r_x(void)
{
    unsigned u = vu;
    float inv = tb_recip(tb_i2f((int32_t)(u > 1 ? u - 1 : 1)));
    for (unsigned j = 0; j < u; ++j) A1[j] = u > 1 ? 2.0f * tb_i2f((int32_t)j) * inv - 1.0f : 0.0f;
    return A1[0];
}

static NI float t_zero(void) { return vin[1] * vin[2]; }
static NI float t_under(void) { return bits_f(vbits[2]) * bits_f(vbits[2]); }   /* ~1e-30 squared */
static NI float t_denorm(void) { return bits_f(vbits[0]) * 2.0f; }
static NI float t_over(void) { return bits_f(vbits[3]) * bits_f(vbits[3]); }    /* ~6e29 squared */
static NI float t_invalid(void) { float inf = bits_f(vbits[1]); return inf - inf; }
static NI float t_divzero(void) { return vin[0] / vin[1]; }

typedef struct { unsigned id; float (*fn)(void); } step_t;
static const step_t maths[] = {
    {170, r_inv}, {171, r_zero}, {172, r_x},
};
static const step_t faults[] = {
    {201, t_zero}, {202, t_under}, {203, t_denorm}, {204, t_over}, {205, t_invalid}, {206, t_divzero},
};

static unsigned run(const step_t *s, unsigned n, unsigned end)
{
    tb_crumb_rearm();
    for (unsigned i = 0; i < n; ++i) {
        CK(s[i].id);
        sink = s[i].fn();
    }
    CK(end);
    tb_crumb_armed = 0;   /* no flash writes once the test is over */
    return end;
}
unsigned tb_selftest(void) { return run(maths, sizeof maths / sizeof maths[0], 199); }
unsigned tb_selftest_faults(void) { return run(faults, sizeof faults / sizeof faults[0], 249); }
