/* Float fault test (GLO, KNOB 4). Deliberately triggers each kind of float
 * exception (201-206), in functions the compiler can't fold, with a flash
 * checkpoint before each, so if the FM-1 resets, the next boot shows which
 * kind it can't take. (V09-V14 used this to find the division-by-zero reset.) */
#include "selftest.h"
#include "crumb.h"
#include "tbmath.h"

#define NI __attribute__((noinline))

static volatile float vin[8] = {1.0f, 0.0f, 261.63f, 0.5f, 44100.0f, 3.0f, 0.125f, 0.25f};
static volatile uint32_t vbits[4] = {0x00010000u /* denormal */, 0x7f800000u /* inf */, 0x0d800000u, 0x71000000u};
static volatile float sink;

static float bits_f(uint32_t b) { union { uint32_t i; float f; } u; u.i = b; return u.f; }

static NI float t_zero(void) { return vin[1] * vin[2]; }
static NI float t_under(void) { return bits_f(vbits[2]) * bits_f(vbits[2]); }   /* ~1e-30 squared */
static NI float t_denorm(void) { return bits_f(vbits[0]) * 2.0f; }
static NI float t_over(void) { return bits_f(vbits[3]) * bits_f(vbits[3]); }    /* ~6e29 squared */
static NI float t_invalid(void) { float inf = bits_f(vbits[1]); return inf - inf; }
static NI float t_divzero(void) { return vin[0] / vin[1]; }

typedef struct { unsigned id; float (*fn)(void); } step_t;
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
unsigned tb_selftest_faults(void) { return run(faults, sizeof faults / sizeof faults[0], 249); }
