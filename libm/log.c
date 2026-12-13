// log, log2, log10, log1p. x = 2^k * m, m в [0.709, 1.418), m попадает в
// одну из 128 корзин с точкой c: log(x) = k*ln2 - log(invc) + log1p(z),
// z = m*invc - 1. Произведение m*invc берём точно (Деккер), поэтому z —
// пара double без потерь, а log1p(z) при |z| <= 2^-8 — Тейлор до z^8.
// Сумма собирается как hi + lo, округление одно, в самом конце: ~0.501 ULP.
// Корзина с 1.0 стоит по центру (invc = 1), так что около единицы, где
// результат крошечный, ничего не сокращается.

#include "log_data.h"

#define D pcm_log_data

// log1p(z) - z = -z^2/2 + z^3/3 - ... + z^8/8 (минус)
#define C2 -0.5
#define C3 0x1.5555555555555p-2
#define C4 -0.25
#define C5 0x1.999999999999ap-3
#define C6 -0x1.5555555555555p-3
#define C7 0x1.2492492492492p-3
#define C8 -0.125

// log1p(z) - z для |z| <= 2^-8
static inline double log1p_tail(double z)
{
    double zz = z * z;
    return zz * (C2 + z * C3 + zz * (C4 + z * C5) + zz * zz * (C6 + z * C7 + zz * C8));
}

// ln(x) как hi + *lo, без финального округления. ix — биты положительного
// нормального x, kadj — поправка порядка (для субнормалей).
static inline double log_core(uint64_t ix, int kadj, double *lo)
{
    uint64_t tmp = ix - PCM_LOG_OFF;
    int j = (int)((tmp >> (52 - PCM_LOG_BITS)) % PCM_LOG_N);
    double k = (double)(((int64_t)tmp >> 52) + kadj);
    double m = asf64(ix - (tmp & 0xfff0000000000000ull));

    double invc = D.tab[j].invc;
    double p = m * invc;
    double z1 = p - 1.0;                 // точно: p около 1
    double z2 = two_prod_err(m, invc, p);
    double q = log1p_tail(z1 + z2);

    double hi1 = k * D.ln2hi + D.tab[j].logc_hi; // точно: оба кратны 2^-42
    double s = hi1 + z1;
    *lo = two_sum_err(hi1, z1, s) + z2 + (k * D.ln2lo + D.tab[j].logc_lo) + q;
    return s;
}

// Общий вход: спецслучаи и субнормали. Возвращает 1, если *res уже ответ.
static inline int log_special(double x, uint64_t *ix, int *kadj, double *res)
{
    uint64_t u = asu64(x);
    *kadj = 0;
    if (u - 0x0010000000000000ull < 0x7ff0000000000000ull - 0x0010000000000000ull) {
        *ix = u;
        return 0;
    }
    if ((u & 0x7fffffffffffffffull) == 0) {
        *res = pcm_pole(1);
        return 1;
    }
    if (u == 0x7ff0000000000000ull || x != x) {
        *res = x + x;
        return 1;
    }
    if (u >> 63) {
        *res = pcm_domain(x);
        return 1;
    }
    *ix = asu64(x * 0x1p52); // субнормаль
    *kadj = -52;
    return 0;
}

double log(double x)
{
    uint64_t ix;
    int kadj;
    double r, lo;
    if (log_special(x, &ix, &kadj, &r))
        return r;
    double hi = log_core(ix, kadj, &lo);
    return hi + lo;
}

// ln(x) * (C_hi + C_lo) в двойной точности, округление одно.
static inline double log_scaled(double x, double chi, double clo)
{
    uint64_t ix;
    int kadj;
    double r, lo;
    if (log_special(x, &ix, &kadj, &r))
        return r;
    double s = log_core(ix, kadj, &lo);
    double h = s + lo;
    double l = lo - (h - s);
    double p = h * chi;
    return p + (two_prod_err(h, chi, p) + h * clo + l * chi);
}

double log2(double x)
{
    return log_scaled(x, D.invln2hi, D.invln2lo);
}

double log10(double x)
{
    return log_scaled(x, D.invln10hi, D.invln10lo);
}

double log1p(double x)
{
    uint64_t ix = asu64(x);
    uint64_t ax = ix & 0x7fffffffffffffffull;

    if (ax < 0x3c90000000000000ull) { // |x| < 2^-54: log1p(x) = x - x^2/2 ~ x
        if (ax == 0)
            return x;
        if (ax < 0x0010000000000000ull) {
            force_eval(x * x);
            errno = ERANGE;
        }
        return x - x * x;
    }
    if (ix >= 0xbff0000000000000ull) { // x <= -1 (и отрицательные NaN)
        if (x != x)
            return x + x;
        return x == -1.0 ? pcm_pole(1) : pcm_domain(x);
    }
    if (ax >= 0x7ff0000000000000ull)
        return x + x;
    // |x| < 2^-8: ряд прямо от x, он тут точный. Через 1 + x нельзя:
    // поправка за потерянные биты сама округляется на ~0.25 ULP.
    if (ax < 0x3f70000000000000ull)
        return x + log1p_tail(x);

    // 1 + x теряет младшие биты x: c — то, что потерялось, точно.
    // log1p(x) = log(u) + log(1 + c/u) ~ log(u) + c/u.
    double u = 1.0 + x;
    double c = x - (u - 1.0);
    uint64_t iu = asu64(u);
    double lo;
    double hi = log_core(iu, 0, &lo);
    return hi + (lo + c / u);
}

float logf(float x)
{
    return pcm_narrowf(log(x));
}

float log2f(float x)
{
    return pcm_narrowf(log2(x));
}

float log10f(float x)
{
    return pcm_narrowf(log10(x));
}

float log1pf(float x)
{
    return pcm_narrowf(log1p(x));
}
