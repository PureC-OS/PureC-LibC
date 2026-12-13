#ifndef PC_LIBM_LOG_DATA_H
#define PC_LIBM_LOG_DATA_H

#include "internal.h"

#define PCM_LOG_BITS 7
#define PCM_LOG_N (1 << PCM_LOG_BITS)
#define PCM_LOG_OFF 0x3fe6b00000000000ull

// tab[j]: invc ~ 1/центр корзины, logc_hi + logc_lo = -log(invc) точно
PCM_HIDDEN extern const struct pcm_log_data {
    double ln2hi, ln2lo;
    double invln2hi, invln2lo;
    double invln10hi, invln10lo;
    struct { double invc, logc_hi, logc_lo; } tab[PCM_LOG_N];
} pcm_log_data;

// log1p(z) - z = -z^2/2 + z^3/3 - ... + z^8/8 (минус)
#define C2 -0.5
#define C3 0x1.5555555555555p-2
#define C4 -0.25
#define C5 0x1.999999999999ap-3
#define C6 -0x1.5555555555555p-3
#define C7 0x1.2492492492492p-3
#define C8 -0.125

// log1p(z) - z для |z| <= 2^-8
static inline double pcm_log1p_tail(double z)
{
    double zz = z * z;
    return zz * (C2 + z * C3 + zz * (C4 + z * C5) + zz * zz * (C6 + z * C7 + zz * C8));
}

// ln(x) как hi + *lo, без финального округления. ix — биты положительного
// нормального x, kadj — поправка порядка (для субнормалей).
static inline double pcm_log_core(uint64_t ix, int kadj, double *lo)
{
    uint64_t tmp = ix - PCM_LOG_OFF;
    int j = (int)((tmp >> (52 - PCM_LOG_BITS)) % PCM_LOG_N);
    double k = (double)(((int64_t)tmp >> 52) + kadj);
    double m = asf64(ix - (tmp & 0xfff0000000000000ull));

    double invc = pcm_log_data.tab[j].invc;
    double p = m * invc;
    double z1 = p - 1.0;                 // точно: p около 1
    double z2 = two_prod_err(m, invc, p);
    double q = pcm_log1p_tail(z1 + z2);

    double hi1 = k * pcm_log_data.ln2hi + pcm_log_data.tab[j].logc_hi; // точно: оба кратны 2^-42
    double s = hi1 + z1;
    *lo = two_sum_err(hi1, z1, s) + z2 + (k * pcm_log_data.ln2lo + pcm_log_data.tab[j].logc_lo) + q;
    return s;
}

// ln(hi + lo) = результат + *rlo, hi — положительное нормальное, |lo| << hi
static inline double pcm_log_pair(double hi, double lo, double *rlo)
{
    double l;
    double s = pcm_log_core(asu64(hi), 0, &l);
    *rlo = l + lo / hi;
    return s;
}

#endif
