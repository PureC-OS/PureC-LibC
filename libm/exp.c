// exp и exp2. Схема Танга: x = k*ln2/N + r, |r| <= ln2/(2N), N = 128.
// exp(x) = 2^(k/N) * e^r, 2^(k/N) = 2^(k>>7) * tab[k&127], а e^r - 1 —
// Тейлор 5-й степени: на таком крошечном r хвост ~1e-19, Ремез не нужен.
// Итоговая ошибка ~0.502 ULP.

#include "exp_data.h"

#define N PCM_EXP_N
#define T pcm_exp_data.tab
// Результат у границы диапазона: масштаб 2^(k>>7) сам в double не влезает.
// Сверху сдвигаем на 2^1009, снизу на 2^-1022 и аккуратно округляем сразу
// в сетку субнормалей, без двойного округления.
double pcm_exp_special(double tmp, uint64_t sbits, int positive)
{
    if (positive) {
        double scale = asf64(sbits - (1009ull << 52));
        double y = 0x1p1009 * (scale + scale * tmp);
        if (y == INFINITY)
            errno = ERANGE;
        return y;
    }
    double scale = asf64(sbits + (1022ull << 52));
    double y = scale + scale * tmp;
    if (y < 1.0) {
        double y0 = y;
        double lo = scale - y + scale * tmp;
        double hi = 1.0 + y;
        lo = 1.0 - hi + y + lo;
        y = (hi + lo) - 1.0;
        if (y == 0.0)
            y = 0.0;
        if (tmp != 0.0 || y != y0) {
            force_eval(0x1p-1022 * 0x1p-1022);
            errno = ERANGE;
        }
    }
    return 0x1p-1022 * y;
}

static inline double finish(double tmp, uint64_t ki, int special, int positive)
{
    uint64_t j = ki % N;
    uint64_t sbits = asu64(T[j].hi) + ((ki - j) << (52 - PCM_EXP_BITS));
    tmp += T[j].tail;
    if (special)
        return pcm_exp_special(tmp, sbits, positive);
    double scale = asf64(sbits);
    return scale + scale * tmp;
}

double exp(double x)
{
    uint64_t ix = asu64(x);
    uint32_t top = (ix >> 52) & 0x7ff;
    int special = 0;

    // |x| < 2^-54 или |x| >= 512 (сюда же inf и NaN)
    if (top - 0x3c9 >= 0x408 - 0x3c9) {
        if (top < 0x3c9)
            return 1.0 + x;
        if (top == 0x7ff)
            return ix == 0xfff0000000000000ull ? 0.0 : x + 1.0;
        if (x > EXP_OVF)
            return pcm_overflow(0);
        if (x < EXP_UFL)
            return pcm_underflow(0);
        special = 1;
    }

    double kd = x * pcm_exp_data.invln2n + SHIFT;
    uint64_t ki = asu64(kd);
    kd -= SHIFT;
    double r = x - kd * pcm_exp_data.ln2hi_n - kd * pcm_exp_data.ln2lo_n;
    double r2 = r * r;
    double tmp = r + r2 * (E2 + r * E3) + r2 * r2 * (E4 + r * E5);
    return finish(tmp, ki, special, kd > 0);
}

double exp2(double x)
{
    uint64_t ix = asu64(x);
    uint32_t top = (ix >> 52) & 0x7ff;
    int special = 0;

    if (top - 0x3c9 >= 0x408 - 0x3c9) {
        if (top < 0x3c9)
            return 1.0 + x;
        if (top == 0x7ff)
            return ix == 0xfff0000000000000ull ? 0.0 : x + 1.0;
        if (x >= 1024.0)
            return pcm_overflow(0);
        if (x <= -1075.0)
            return pcm_underflow(0);
        special = 1;
    }

    // x*N точно (степень двойки), r = x - k/N тоже точно.
    double kd = x * N + SHIFT;
    uint64_t ki = asu64(kd);
    kd -= SHIFT;
    double r = x - kd * (1.0 / N);
    double r2 = r * r;
    double tmp = r * B1 + r2 * (B2 + r * B3) + r2 * r2 * (B4 + r * B5);
    return finish(tmp, ki, special, kd > 0);
}

// expm1: те же x = k*ln2/N + r и таблица, но e^x - 1 собирается из
// точных кусков: scale + scale*r (Деккер), минус 1 (тоже точно), а всё
// мелкое — в lo. Округление одно, в конце; у нуля ничего не сокращается.
double expm1(double x)
{
    uint64_t ix = asu64(x);
    uint64_t ax = ix & 0x7fffffffffffffffull;

    if (ax < 0x3c90000000000000ull) { // |x| < 2^-54: e^x - 1 ~ x
        if (ax == 0)
            return x;
        if (ax < 0x0010000000000000ull) {
            force_eval(x * x);
            errno = ERANGE;
        }
        return x + x * x;
    }
    if (ax < 0x3f60000000000000ull) { // |x| < 2^-9: ряд прямо от x, без 1 + x
        double x2 = x * x;
        return x + (x2 * (E2 + x * E3) + x2 * x2 * (E4 + x * E5 + x2 * (E6 + x * E7)));
    }
    if (ax >= 0x7ff0000000000000ull)
        return ix == 0xfff0000000000000ull ? -1.0 : x + x;
    if (x > 0x1.4cp+5) // e^x > 2^60: -1 уже ничего не значит, переполнение exp разрулит
        return exp(x);
    if (x < -0x1.2b708872320e1p+5) // e^x < 2^-54: ответ -1 (неточно)
        return 0x1p-1022 - 1.0;

    double kd = x * pcm_exp_data.invln2n + SHIFT;
    uint64_t ki = asu64(kd);
    kd -= SHIFT;
    double rh = x - kd * pcm_exp_data.ln2hi_n; // точно
    double rl = -kd * pcm_exp_data.ln2lo_n;
    double r = rh + rl;
    double r2 = r * r;
    // e^r - 1 - r до r^7: результат тут бывает ~r, и хвост r^6/720 уже
    // больше ULP (у exp результат ~1, ему хватает r^5)
    double p2 = r2 * (E2 + r * E3) + r2 * r2 * (E4 + r * E5 + r2 * (E6 + r * E7));

    uint64_t j = ki % N;
    double scale = asf64(asu64(T[j].hi) + ((ki - j) << (52 - PCM_EXP_BITS)));
    double tail = T[j].tail;

    // scale*(1 + tail)*(1 + r + p2) - 1
    double bh = scale * rh;
    double bl = two_prod_err(scale, rh, bh);
    double small = scale * (tail * (1.0 + r) + rl + p2);
    double s1 = scale + bh;
    double e1 = two_sum_err(scale, bh, s1);
    double s2 = s1 - 1.0;
    double e2 = two_sum_err(s1, -1.0, s2);
    return s2 + (e1 + e2 + bl + small);
}

float expm1f(float x)
{
    return pcm_narrowf(expm1(x));
}

float expf(float x)
{
    return pcm_narrowf(exp(x));
}

float exp2f(float x)
{
    return pcm_narrowf(exp2(x));
}
