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

#endif
