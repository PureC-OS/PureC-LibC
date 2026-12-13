// pow(x, y) = e^(y * ln|x|). Вся соль в том, что y*ln|x| бывает до ~745,
// и ошибка в нём напрямую становится относительной ошибкой ответа. Поэтому
// ln|x| считаем с запасом (~2^-75): та же таблица, что у log, но главный
// член z^2/2 ряда берём точно по Деккеру, а не округлённым. Потом y*ln|x|
// как пара double и exp от пары той же таблицей, что у exp.
// Спецслучаи — по C11 Annex F, все до одного.

#include "exp_data.h"
#include "log_data.h"

#define LD pcm_log_data
#define ED pcm_exp_data

// log1p(z) = z - z^2/2 + z^3 * (1/3 - z/4 + ... ), до z^10
#define P3 0x1.5555555555555p-2
#define P4 -0.25
#define P5 0x1.999999999999ap-3
#define P6 -0x1.5555555555555p-3
#define P7 0x1.2492492492492p-3
#define P8 -0.125
#define P9 0x1.c71c71c71c71cp-4
#define P10 -0x1.999999999999ap-4

// 0 — не целое, 1 — нечётное, 2 — чётное
static int int_class(uint64_t iy)
{
    int e = (int)((iy >> 52) & 0x7ff) - 0x3ff;
    if (e < 0)
        return 0;
    if (e > 52)
        return 2;
    uint64_t one = 1ull << (52 - e);
    if (iy & (one - 1))
        return 0;
    return (iy & one) ? 1 : 2;
}

// ln(x) = hi + *lo с относительной точностью ~2^-75
static inline double log_dd(uint64_t ix, int kadj, double *lo)
{
    uint64_t tmp = ix - PCM_LOG_OFF;
    int j = (int)((tmp >> (52 - PCM_LOG_BITS)) % PCM_LOG_N);
    double k = (double)(((int64_t)tmp >> 52) + kadj);
    double m = asf64(ix - (tmp & 0xfff0000000000000ull));

    double invc = LD.tab[j].invc;
    double p = m * invc;
    double z1 = p - 1.0;
    double z2 = two_prod_err(m, invc, p);

    // -(z1 + z2)^2 / 2 = -z1^2/2 - z1*z2 (z2^2 уже ниже всякого шума)
    double sq = z1 * z1;
    double qh = -0.5 * sq;
    double ql = -0.5 * two_prod_err(z1, z1, sq) - z1 * z2;

    double z = z1 + z2;
    double zz = z * z;
    double rest = zz * z * (P3 + z * P4 + zz * (P5 + z * P6)
                  + zz * zz * (P7 + z * P8 + zz * (P9 + z * P10)));

    double hi1 = k * LD.ln2hi + LD.tab[j].logc_hi; // точно
    double s = hi1 + z1;
    double e1 = two_sum_err(hi1, z1, s);
    double h = s + qh;
    double e2 = two_sum_err(s, qh, h);
    *lo = e1 + e2 + ql + z2 + (k * LD.ln2lo + LD.tab[j].logc_lo) + rest;
    return h;
}

// e^(eh + el), знак sign. Как exp, только r поправляется на el.
static inline double exp_dd(double eh, double el, uint32_t sign)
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

    double kd = eh * ED.invln2n + SHIFT;
    uint64_t ki = asu64(kd);
    kd -= SHIFT;
    double r = (eh - kd * ED.ln2hi_n) + (el - kd * ED.ln2lo_n);
    double r2 = r * r;
    double tmp = r + r2 * (E2 + r * E3) + r2 * r2 * (E4 + r * E5);

    uint64_t j = ki % PCM_EXP_N;
    uint64_t sbits = asu64(ED.tab[j].hi) + ((ki - j) << (52 - PCM_EXP_BITS));
    tmp += ED.tab[j].tail;
    double y;
    if (special) {
        y = pcm_exp_special(tmp, sbits, kd > 0);
    } else {
        double scale = asf64(sbits);
        y = scale + scale * tmp;
    }
    return sign ? -y : y;
}

// x = 2^e, y целое: ответ 2^(e*y) ровно, без всякого логарифма. Иначе
// pow(-2, -1075) мог бы промахнуться мимо правильного нуля.
static double pow2_exact(int e, double y, uint32_t sign)
{
    double n = e * y;
    if (n > 1023)
        return pcm_overflow(sign);
    if (n < -1074)
        return pcm_underflow(sign);
    double r = n >= -1022 ? asf64((uint64_t)((int)n + 1023) << 52)
                          : asf64(1ull << ((int)n + 1074));
    return sign ? -r : r;
}

double pow(double x, double y)
{
    uint64_t ix = asu64(x), iy = asu64(y);
    uint64_t ax = ix & 0x7fffffffffffffffull, ay = iy & 0x7fffffffffffffffull;
    uint32_t sign = 0;
    int kadj = 0;

    if (ay == 0 || ix == 0x3ff0000000000000ull)
        return 1.0; // pow(x, ±0) и pow(1, y) — единица даже для NaN
    if (ax > 0x7ff0000000000000ull || ay > 0x7ff0000000000000ull)
        return x + y;

    if (ay == 0x7ff0000000000000ull) { // y = ±inf
        if (ax == 0x3ff0000000000000ull)
            return 1.0; // pow(-1, ±inf)
        if ((ax < 0x3ff0000000000000ull) == (iy >> 63))
            return INFINITY;
        return 0.0;
    }

    if (ax == 0 || ax == 0x7ff0000000000000ull) {
        int cls = int_class(iy);
        uint32_t neg = (ix >> 63) && cls == 1;
        if (ax == 0) {
            if (iy >> 63)
                return pcm_pole(neg);
            return neg ? -0.0 : 0.0;
        }
        if (iy >> 63)
            return neg ? -0.0 : 0.0;
        return neg ? -INFINITY : INFINITY;
    }

    if (ix >> 63) {
        int cls = int_class(iy);
        if (cls == 0)
            return pcm_domain(x);
        sign = cls == 1;
        ix = ax;
    }

    if (ix < 0x0010000000000000ull) { // субнормаль
        ix = asu64(asf64(ix) * 0x1p52);
        kadj = -52;
    }

    // |y| >= 2^64: при |x| != 1 ответ гарантированно inf или 0
    if (ay >= 0x43f0000000000000ull) {
        if ((ix > 0x3ff0000000000000ull) == !(iy >> 63))
            return pcm_overflow(sign);
        return pcm_underflow(sign);
    }

    if ((ix & 0x000fffffffffffffull) == 0 && int_class(iy) != 0 && ay < 0x4130000000000000ull)
        return pow2_exact((int)(ix >> 52) - 1023 + kadj, y, sign);

    double lo;
    double hi = log_dd(ix, kadj, &lo);
    double eh = y * hi;
    double el = two_prod_err(y, hi, eh) + y * lo;
    // Нормализуем пару: lo у логарифма бывает ~1e-8, после умножения на
    // огромный y el вырастает до ~0.004, и r в exp вылезает за свой отрезок
    // |r| <= ln2/256, где полином уже не тянет.
    double e = eh + el;
    el = el - (e - eh);
    return exp_dd(e, el, sign);
}

float powf(float x, float y)
{
    return pcm_narrowf(pow(x, y));
}
