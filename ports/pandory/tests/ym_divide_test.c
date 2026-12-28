/* The FM resampler's 64-bit integer division by 71590905 (14318181 * 5) against the double division it was replaced with.
 * Numerators: every value around multiples of the divisor (where truncation could differ) and random values over the range
 * the chip can reach (|sample| < 2^17 times 14318181 times 4, far below 2^53). Quotients must be identical. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef MUTANT
#define DIV(n) ((int32_t)((double)(n) / 71590906.0))
#else
#define DIV(n) ((int32_t)((double)(n) / 71590905.0))
#endif
static uint64_t rng = 88172645463325252ull;
static uint64_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return rng; }
int main(void)
{
    const int64_t D = 71590905, LIMIT = (int64_t)(1 << 17) * 14318181 * 4;
    unsigned long bad = 0, total = 0;
    for (int64_t k = -(LIMIT / D); k <= LIMIT / D; k += 1 + (int64_t)(rnd() % 3))
        for (int64_t off = -3; off <= 3; ++off) {
            int64_t n = k * D + off, n2 = k * D + D + off - 3;
            int64_t v[2] = { n, n2 };
            for (int i = 0; i < 2; ++i) { ++total; if (v[i] / D != DIV(v[i])) { if (bad++ < 5) printf("FAIL n=%lld: int %lld double %d\n", (long long)v[i], (long long)(v[i] / D), (int)DIV(v[i])); } }
        }
    for (int i = 0; i < 20000000; ++i) {
        int64_t n = (int64_t)(rnd() % (uint64_t)(2 * LIMIT)) - LIMIT;
        ++total;
        if (n / D != DIV(n)) { if (bad++ < 5) printf("FAIL n=%lld\n", (long long)n); }
    }
    printf("%lu numerators, %lu mismatches\n", total, bad);
    return bad != 0;
}
