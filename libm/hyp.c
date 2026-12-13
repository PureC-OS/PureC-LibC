// sinh, cosh, tanh. Всё на таблице exp:
//   |x| < 0.5  — ряды (sinh до x^17, cosh до x^16), там e^x - e^-x сократилось бы
//   |x| < 22   — e^x парой double, e^-x = 1/e^x тоже парой, разность/сумма
//                без потерь, одно округление в конце
//   |x| >= 22  — e^-x уже ниже всякого шума: e^(|x| - ln2), с переполнением
// tanh = sinh/cosh делением пар.

#include "exp_data.h"
#include "log_data.h"

#define P0 0x1.5555555555555p-3 // 1/3!
#define P1 0x1.1111111111111p-7
#define P2 0x1.a01a01a01a01ap-13
#define P3 0x1.71de3a556c734p-19
#define P4 0x1.ae64567f544e4p-26
#define P5 0x1.6124613a86d09p-33
#define P6 0x1.ae7f3e733b81fp-41
#define P7 0x1.952c77030ad4ap-49 // 1/17!
#define Q0 0.5                  // 1/2!
#define Q1 0x1.5555555555555p-5
#define Q2 0x1.6c16c16c16c17p-10
#define Q3 0x1.a01a01a01a01ap-16
#define Q4 0x1.27e4fb7789f5cp-22
#define Q5 0x1.1eed8eff8d898p-29
#define Q6 0x1.93974a8c07c9dp-37
#define Q7 0x1.ae7f3e733b81fp-45 // 1/16!

#define P0LO 0x1.5555555555555p-57 // 1/6 - P0

// Главные члены рядов (x^3/6 и x^2/2) считаем точно, остальное обычной
// арифметикой: они уже на порядки меньше.
static inline double sinh_series(double x, double *lo)
{
    double s = x * x;
    double sl = two_prod_err(x, x, s);
    double r3 = x * s;
    double r3l = two_prod_err(x, s, r3) + x * sl;
    double t = r3 * P0;
    double tl = two_prod_err(r3, P0, t) + r3l * P0 + r3 * P0LO;
    double q = P1 + s * (P2 + s * P3) + s * s * s * (P4 + s * (P5 + s * (P6 + s * P7)));
    double h = x + t;
    *lo = two_sum_err(x, t, h) + tl + r3 * s * q;
    return h;
}

static inline double cosh_series(double x, double *lo)
{
    double s = x * x;
    double sl = two_prod_err(x, x, s);
    double hz = 0.5 * s;
    double q = Q1 + s * (Q2 + s * Q3) + s * s * s * (Q4 + s * (Q5 + s * (Q6 + s * Q7)));
    double h = 1.0 + hz;
    *lo = two_sum_err(1.0, hz, h) + 0.5 * sl + s * s * q;
    return h;
}

// e^ax и e^-ax парами, 0.5 <= ax < 22
static inline void exp_both(double ax, double *eh, double *el, double *fh, double *fl)
{
    *eh = pcm_exp_pair(ax, el);
    double f = 1.0 / *eh;
    double p = f * *eh;
    double pe = two_prod_err(f, *eh, p);
    *fh = f;
    *fl = (((1.0 - p) - pe) - f * *el) * f;
}

static inline double tiny(double x)
{
    if ((asu64(x) & 0x7ff0000000000000ull) == 0) {
        force_eval(x * x);
        errno = ERANGE;
    }
    return x;
}

double sinh(double x)
{
    uint64_t ax_bits = asu64(x) & 0x7fffffffffffffffull;
    double ax = asf64(ax_bits);
    double r, lo;

    if (ax_bits < 0x3e30000000000000ull) // |x| < 2^-28
        return ax_bits ? tiny(x) + x * 0x1p-60 : x;
    if (ax_bits >= 0x7ff0000000000000ull)
        return x + x;
    if (ax < 0.5) {
        r = sinh_series(x, &lo);
        return r + lo;
    }
    if (ax < 22.0) {
        double eh, el, fh, fl;
        exp_both(ax, &eh, &el, &fh, &fl);
        double d = eh - fh;
        r = 0.5 * (d + (two_sum_err(eh, -fh, d) + el - fl));
    } else {
        r = pcm_exp_dd(ax - pcm_log_data.ln2hi, -pcm_log_data.ln2lo, 0);
    }
    return x < 0 ? -r : r;
}

double cosh(double x)
{
    uint64_t ax_bits = asu64(x) & 0x7fffffffffffffffull;
    double ax = asf64(ax_bits);
    double lo;

    if (ax_bits < 0x3e40000000000000ull) // |x| < 2^-27: 1 (неточно, если x != 0)
        return 1.0 + ax * ax;
    if (ax_bits >= 0x7ff0000000000000ull)
        return x * x;
    if (ax < 0.5) {
        double h = cosh_series(ax, &lo);
        return h + lo;
    }
    if (ax < 22.0) {
        double eh, el, fh, fl;
        exp_both(ax, &eh, &el, &fh, &fl);
        double sm = eh + fh;
        return 0.5 * (sm + (two_sum_err(eh, fh, sm) + el + fl));
    }
    return pcm_exp_dd(ax - pcm_log_data.ln2hi, -pcm_log_data.ln2lo, 0);
}

double tanh(double x)
{
    uint64_t ax_bits = asu64(x) & 0x7fffffffffffffffull;
    double ax = asf64(ax_bits);
    double sh, sl, ch, cl;

    if (ax_bits < 0x3e30000000000000ull) // |x| < 2^-28
        return ax_bits ? tiny(x) - x * 0x1p-60 : x;
    if (ax_bits >= 0x7ff0000000000000ull) {
        if (x != x)
            return x + x;
        return x < 0 ? -1.0 : 1.0;
    }
    if (ax >= 22.0) // 1 - 2e^-44: округляется в 1 (неточно)
        return x < 0 ? 0x1p-60 - 1.0 : 1.0 - 0x1p-60;
    if (ax < 0.5) {
        sh = sinh_series(ax, &sl);
        ch = cosh_series(ax, &cl);
    } else {
        double eh, el, fh, fl;
        exp_both(ax, &eh, &el, &fh, &fl);
        sh = eh - fh;
        sl = two_sum_err(eh, -fh, sh) + el - fl;
        ch = eh + fh;
        cl = two_sum_err(eh, fh, ch) + el + fl;
    }
    double a = sh + sl, al = sl - (a - sh);
    double b = ch + cl, bl = cl - (b - ch);
    double q = a / b;
    double p = q * b;
    double r = q + (((a - p) - two_prod_err(q, b, p)) + al - q * bl) / b;
    return x < 0 ? -r : r;
}

float sinhf(float x)
{
    return pcm_narrowf(sinh(x));
}

float coshf(float x)
{
    return pcm_narrowf(cosh(x));
}

float tanhf(float x)
{
    return pcm_narrowf(tanh(x));
}
