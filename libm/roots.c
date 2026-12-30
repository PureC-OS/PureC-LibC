// cbrt и hypot.
// cbrt: x = a*2^(3k), a в [1, 8). Грубое приближение по битам (порядок / 3),
//   три шага Галлея (каждый утраивает число верных битов), потом одна
//   поправка y + (a - y^3)/(3y^2), где a - y^3 считается точно.
// hypot: порядки уводим к [1, 2), x^2 + y^2 и корень — парами, обратно
//   масштабом. Если ответ уходит в субнормали — сначала округление к
//   нечётному, чтобы масштаб округлил один раз.

#include "internal.h"

double cbrt(double x)
{
    uint64_t u = asu64(x);
    uint64_t sign = u & 0x8000000000000000ull;
    uint64_t au = u & 0x7fffffffffffffffull;
    int k0 = 0;

    if (au == 0 || au >= 0x7ff0000000000000ull)
        return x + x; // ±0, ±inf, NaN как есть
    if (au < 0x0010000000000000ull) { // субнормаль: *2^54, cbrt даст 2^18
        au = asu64(asf64(au) * 0x1p54);
        k0 = -18;
    }
    // x = a * 2^(3k), a в [1, 8): дальше ничего не переполняется
    int e = (int)(au >> 52) - 1023;
    int k = (e >= 0 ? e : e - 2) / 3; // floor(e / 3)
    double a = asf64((au & 0x000fffffffffffffull) | ((uint64_t)(1023 + e - 3 * k) << 52));

    // приближение ~7%: порядок / 3 прямо в битах, потом три шага Галлея
    int64_t d = (int64_t)asu64(a) - (int64_t)0x3ff0000000000000ll;
    double y = asf64((uint64_t)(0x3ff0000000000000ll + d / 3));
    for (int i = 0; i < 3; i++) {
        double y3 = y * y * y;
        y = y * ((y3 + 2.0 * a) / (2.0 * y3 + a));
    }
    // a - y^3 точно: y^2 и y^3 парами, затем одна поправка
    double s = y * y;
    double sl = two_prod_err(y, y, s);
    double t = y * s;
    double tl = two_prod_err(y, s, t) + y * sl;
    double r = (a - t) - tl;
    y = y + r / (3.0 * s);
    y *= asf64((uint64_t)(1023 + k + k0) << 52); // y в [1, 2), степень в диапазоне: точно
    return asf64(asu64(y) | sign);
}

float cbrtf(float x)
{
    return pcm_narrowf(cbrt(x));
}

double hypot(double x, double y)
{
    uint64_t ax = asu64(x) & 0x7fffffffffffffffull, ay = asu64(y) & 0x7fffffffffffffffull;

    if (ax == 0x7ff0000000000000ull || ay == 0x7ff0000000000000ull)
        return INFINITY; // inf главнее NaN
    if (ax > 0x7ff0000000000000ull || ay > 0x7ff0000000000000ull)
        return x + y;
    if (ax < ay) {
        uint64_t t = ax;
        ax = ay;
        ay = t;
    }
    double a = asf64(ax), b = asf64(ay);
    if (ay == 0)
        return a;
    int ea = (int)(ax >> 52), eb = (int)(ay >> 52);
    if (ea - eb > 60) // b ниже половины ULP у a: a (неточно)
        return a + b;

    int e = 0; // a*2^-e в [1, 2)
    if (ea == 0) { // субнормали: оба наверх на 2^54
        a *= 0x1p54;
        b *= 0x1p54;
        e = -54;
        ea = (int)(asu64(a) >> 52);
    }
    int sh = ea - 1023;
    double sc = asf64((uint64_t)(1023 - sh) << 52); // sh <= 1023 -> 2^-sh нормальный, кроме 1023
    if (sh == 1023)
        sc = 0x1p-1023;
    a *= sc;
    b *= sc;
    e += sh;

    double a2 = a * a, a2l = two_prod_err(a, a, a2);
    double b2 = b * b, b2l = two_prod_err(b, b, b2);
    double s = a2 + b2;
    double sl = two_sum_err(a2, b2, s) + a2l + b2l;
    double rl, r = sqrt_dd(s, sl, &rl);

    // обратно на 2^e: может переполниться или уйти в субнормали
    double rr = r + rl;
    int er = (int)(asu64(rr) >> 52) - 1023;
    double res;
    if (e + er < -1022) {
        // субнормаль: к нечётному на 53 битах, потом масштаб округлит один раз
        double odd = add_odd(r, rl);
        double p2 = asf64(1ull << (e + 1074)); // e >= -1074
        res = odd * p2;
        if (rl != 0 || res / p2 != odd)
            errno = ERANGE;
        return res;
    }
    res = rr * asf64((uint64_t)(1023 + e) << 52);
    if (asu64(res) == 0x7ff0000000000000ull)
        errno = ERANGE;
    return res;
}

float hypotf(float x, float y)
{
    return pcm_narrowf(hypot(x, y));
}
