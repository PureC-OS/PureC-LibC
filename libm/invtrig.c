// atan, atan2, asin, acos — всё через одно ядро atan(t) для пары double:
//   t > 1        — atan t = pi/2 - atan(1/t)
//   t <= 1       — c = ближайшее j/64, atan t = atan c + atan u,
//                  u = (t - c)/(1 + t*c), |u| <= 1/128, ряд до u^11
// asin x = atan(|x| / sqrt(1 - x^2)), acos x = atan(sqrt(1 - x^2) / x),
// 1 - x^2 и корень — тоже парами. Округление одно, в самом конце.

#include "trig_data.h"

#define D pcm_trig_data

// atan u = u - u^3 * (A0 - A1 u^2 + ...)
#define A0 0x1.5555555555555p-2
#define A1 -0x1.999999999999ap-3
#define A2 0x1.2492492492492p-3
#define A3 -0x1.c71c71c71c71cp-4
#define A4 0x1.745d1745d1746p-4

// atan(th + tl) для t >= 0, ответ парой
static double atan_dd(double th, double tl, double *lo)
{
    int inv = 0;
    double h, l;

    th = norm(th, &tl);
    if (th > 0x1p60) { // atan t = pi/2 - 1/t
        h = D.pio2_hi;
        l = D.pio2_lo - 1.0 / th;
        *lo = l;
        return h;
    }
    if (th > 1.0) {
        double vl;
        double v = div_dd(1.0, 0.0, th, tl, &vl);
        th = v;
        tl = vl;
        inv = 1;
    }
    if (th < 0x1p-27) {
        h = th;
        l = tl - th * th * th * A0;
    } else {
        int j = (int)(th * 64.0 + 0.5);
        double c = j * (1.0 / 64.0);
        double nh = th - c; // точно
        double d = th * c;
        double dl = two_prod_err(th, c, d) + tl * c;
        double den = 1.0 + d;
        double denl = two_sum_err(1.0, d, den) + dl;
        double ul;
        double u = div_dd(nh, tl, den, denl, &ul);
        double u2 = u * u;
        double poly = u * u2 * (A0 + u2 * (A1 + u2 * (A2 + u2 * (A3 + u2 * A4))));
        h = D.atan_tab[j].hi + u;
        l = two_sum_err(D.atan_tab[j].hi, u, h) + D.atan_tab[j].lo + ul - poly;
    }
    if (inv) {
        double s = D.pio2_hi - h;
        l = two_sum_err(D.pio2_hi, -h, s) + D.pio2_lo - l;
        h = s;
    }
    *lo = l;
    return h;
}

static inline double tiny(double x)
{
    if ((asu64(x) & 0x7ff0000000000000ull) == 0) {
        force_eval(x * x);
        errno = ERANGE;
    }
    return x;
}

double atan(double x)
{
    uint64_t ax = asu64(x) & 0x7fffffffffffffffull;
    if (ax < 0x3e40000000000000ull) // |x| < 2^-27: atan x = x (неточно)
        return ax ? tiny(x) - x * 0x1p-60 : x;
    if (ax > 0x7ff0000000000000ull)
        return x + x;
    double l, h = atan_dd(asf64(ax), 0.0, &l);
    double r = h + l;
    return x < 0 ? -r : r;
}

double atan2(double y, double x)
{
    uint64_t ix = asu64(x), iy = asu64(y);
    uint64_t ax = ix & 0x7fffffffffffffffull, ay = iy & 0x7fffffffffffffffull;
    int ny = iy >> 63, nx = ix >> 63;
    double h, l;

    if (ax > 0x7ff0000000000000ull || ay > 0x7ff0000000000000ull)
        return x + y;

    if (ay == 0 || ax == 0x7ff0000000000000ull || ay == 0x7ff0000000000000ull || ax == 0) {
        if (ay == 0) { // atan2(±0, x): ±0 или ±pi
            if (nx)
                return ny ? -(D.pi_hi + D.pi_lo) : D.pi_hi + D.pi_lo;
            return y;
        }
        if (ax == 0 || (ay == 0x7ff0000000000000ull && ax != 0x7ff0000000000000ull)) {
            h = D.pio2_hi + D.pio2_lo; // ±pi/2
            return ny ? -h : h;
        }
        if (ay == 0x7ff0000000000000ull) { // оба бесконечны: ±pi/4 или ±3pi/4
            h = nx ? 0x1.2d97c7f3321d2p+1 + 0x1.a79394c9e8a0ap-54 : 0.5 * D.pio2_hi + 0.5 * D.pio2_lo;
            return ny ? -h : h;
        }
        // x = ±inf, y конечный
        if (nx)
            return ny ? -(D.pi_hi + D.pi_lo) : D.pi_hi + D.pi_lo;
        return ny ? -0.0 : 0.0;
    }

    // Оба конечные ненулевые. Порядки уводим к x ~ 1, чтобы деление не
    // переполнилось и не ушло в субнормали раньше времени.
    int ex = (int)(ax >> 52), ey = (int)(ay >> 52);
    double fx = asf64(ax), fy = asf64(ay);
    if (ey - ex > 64) { // |y/x| > 2^63: pi/2 - x/y
        h = D.pio2_hi;
        l = D.pio2_lo;
        if (nx)
            l += fx / fy;
        else
            l -= fx / fy;
    } else if (ex - ey > 64) { // |y/x| < 2^-63: atan ~ y/x
        if (nx) {
            h = D.pi_hi;
            l = D.pi_lo - fy / fx;
        } else {
            // y/x может уйти в субнормали: тогда делим сразу, со всеми флагами
            double q = fy / fx;
            if (q < 0x1p-1022) {
                errno = ERANGE;
                return ny ? -q : q;
            }
            h = q;
            l = 0.0;
        }
    } else {
        // масштаб 2^-(ex-1023) для обоих: x станет в [1, 2), y — в
        // [2^-64, 2^65]. Субнормали сначала поднимаем на 2^100.
        if (ex == 0 || ey == 0) {
            fx *= 0x1p100;
            fy *= 0x1p100;
        } else {
            int sh = ex - 1023;
            double sc = sh < 1023 ? asf64((uint64_t)(1023 - sh) << 52) : 0x1p-1023;
            fx *= sc;
            fy *= sc;
        }
        double tl;
        double t = div_dd(fy, 0.0, fx, 0.0, &tl);
        h = atan_dd(t, tl, &l);
        if (nx) {
            double s = D.pi_hi - h;
            l = two_sum_err(D.pi_hi, -h, s) + D.pi_lo - l;
            h = s;
        }
    }
    double r = h + l;
    return ny ? -r : r;
}

// sqrt(1 - x^2) парой, 0 < |x| < 1
static inline double sqrt1mx2(double ax, double *lo)
{
    double s = ax * ax;
    double sl = two_prod_err(ax, ax, s);
    double w = 1.0 - s;
    double wl = two_sum_err(1.0, -s, w) - sl;
    return sqrt_dd(w, wl, lo);
}

double asin(double x)
{
    uint64_t ax_bits = asu64(x) & 0x7fffffffffffffffull;
    double ax = asf64(ax_bits);

    if (ax_bits < 0x3e40000000000000ull) // |x| < 2^-27: asin x = x (неточно)
        return ax_bits ? tiny(x) + x * 0x1p-60 : x;
    if (ax_bits >= 0x3ff0000000000000ull) { // |x| >= 1, inf, NaN
        if (ax_bits == 0x3ff0000000000000ull) {
            double h = D.pio2_hi + D.pio2_lo;
            return x < 0 ? -h : h;
        }
        return pcm_domain(x); // NaN пропускает молча
    }
    double ql, cl, l;
    double c = sqrt1mx2(ax, &cl);
    double q = div_dd(ax, 0.0, c, cl, &ql);
    double h = atan_dd(q, ql, &l);
    double r = h + l;
    return x < 0 ? -r : r;
}

double acos(double x)
{
    uint64_t ax_bits = asu64(x) & 0x7fffffffffffffffull;
    double ax = asf64(ax_bits);
    double h, l;

    if (ax_bits < 0x3c90000000000000ull) // |x| < 2^-54: pi/2 (неточно)
        return D.pio2_hi + D.pio2_lo;
    if (ax_bits >= 0x3ff0000000000000ull) {
        if (ax_bits == 0x3ff0000000000000ull)
            return x > 0 ? 0.0 : D.pi_hi + D.pi_lo;
        return pcm_domain(x);
    }
    double ql, cl;
    double c = sqrt1mx2(ax, &cl);
    double q = div_dd(c, cl, ax, 0.0, &ql);
    h = atan_dd(q, ql, &l);
    if (x < 0) {
        double s = D.pi_hi - h;
        l = two_sum_err(D.pi_hi, -h, s) + D.pi_lo - l;
        h = s;
    }
    return h + l;
}

float atanf(float x)
{
    return pcm_narrowf(atan(x));
}

float atan2f(float y, float x)
{
    return pcm_narrowf(atan2(y, x));
}

float asinf(float x)
{
    return pcm_narrowf(asin(x));
}

float acosf(float x)
{
    return pcm_narrowf(acos(x));
}
