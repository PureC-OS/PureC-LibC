#ifndef PC_LIBM_EXP_DATA_H
#define PC_LIBM_EXP_DATA_H

#include "internal.h"

#define PCM_EXP_BITS 7
#define PCM_EXP_N (1 << PCM_EXP_BITS)

// tab[j]: 2^(j/N) = hi * (1 + tail)
PCM_HIDDEN extern const struct pcm_exp_data {
    double invln2n, ln2hi_n, ln2lo_n;
    struct { double tail, hi; } tab[PCM_EXP_N];
} pcm_exp_data;

#define SHIFT 0x1.8p52

#define EXP_OVF 0x1.62e42fefa39efp+9
#define EXP_UFL -0x1.74910d52d3052p+9

// e^r - 1 = r + r^2/2! + r^3/3! + r^4/4! + r^5/5!
#define E2 0.5
#define E3 0x1.5555555555555p-3
#define E4 0x1.5555555555555p-5
#define E5 0x1.1111111111111p-7
#define E6 0x1.6c16c16c16c17p-10
#define E7 0x1.a01a01a01a01ap-13

// 2^r - 1 = sum (ln2)^n r^n / n!
#define B1 0x1.62e42fefa39efp-1
#define B2 0x1.ebfbdff82c58fp-3
#define B3 0x1.c6b08d704a0c0p-5
#define B4 0x1.3b2ab6fba4e77p-7
#define B5 0x1.5d87fe78a6731p-10

// Масштаб 2^(k>>7) у краёв диапазона: tmp — e^r - 1 с поправкой таблицы,
// sbits — биты масштаба (могут вылезти за double), positive — знак k.
PCM_HIDDEN double pcm_exp_special(double tmp, uint64_t sbits, int positive);

// e^(eh + el), знак sign. Как exp, только r поправляется на el.
static inline double pcm_exp_dd(double eh, double el, uint32_t sign)
{
    uint32_t top = (asu64(eh) >> 52) & 0x7ff;
    int special = 0;

    if (top - 0x3c9 >= 0x408 - 0x3c9) {
        if (top < 0x3c9) { // |eh| < 2^-54
            double one = 1.0 + eh;
            return sign ? -one : one;
        }
        if (eh > 0x1.63p+9)
            return pcm_overflow(sign);
        if (eh < -0x1.75p+9)
            return pcm_underflow(sign);
        special = 1;
    }

    double kd = eh * pcm_exp_data.invln2n + SHIFT;
    uint64_t ki = asu64(kd);
    kd -= SHIFT;
    double r = (eh - kd * pcm_exp_data.ln2hi_n) + (el - kd * pcm_exp_data.ln2lo_n);
    double r2 = r * r;
    double tmp = r + r2 * (E2 + r * E3) + r2 * r2 * (E4 + r * E5);

    uint64_t j = ki % PCM_EXP_N;
    uint64_t sbits = asu64(pcm_exp_data.tab[j].hi) + ((ki - j) << (52 - PCM_EXP_BITS));
    tmp += pcm_exp_data.tab[j].tail;
    double y;
    if (special) {
        y = pcm_exp_special(tmp, sbits, kd > 0);
    } else {
        double scale = asf64(sbits);
        y = scale + scale * tmp;
    }
    return sign ? -y : y;
}

// e^x = hi + *lo без округления (пара нормализована), только для |x| < 512.
static inline double pcm_exp_pair(double x, double *lo)
{
    double kd = x * pcm_exp_data.invln2n + SHIFT;
    uint64_t ki = asu64(kd);
    kd -= SHIFT;
    double r = x - kd * pcm_exp_data.ln2hi_n - kd * pcm_exp_data.ln2lo_n;
    double r2 = r * r;
    double tmp = r + r2 * (E2 + r * E3) + r2 * r2 * (E4 + r * E5);
    uint64_t j = ki % PCM_EXP_N;
    double scale = asf64(asu64(pcm_exp_data.tab[j].hi) + ((ki - j) << (52 - PCM_EXP_BITS)));
    // Нормализуем: |*lo| <= ulp(hi)/2, иначе хвост до ~0.004 подставляет
    // любые формулы первого порядка (1/(hi+lo) и т.п.).
    double l = scale * (tmp + pcm_exp_data.tab[j].tail);
    double h = scale + l;
    *lo = l - (h - scale);
    return h;
}

#endif
