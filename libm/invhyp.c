// asinh, acosh, atanh — через логарифм от пары double (pcm_log_pair), все
// промежуточные x^2 +- 1, корни и суммы тоже парами, округление одно.
//   asinh x = ln(|x| + sqrt(x^2 + 1))
//   acosh x = ln(x + sqrt((x - 1)(x + 1)))   — у единицы без потерь
//   atanh x = (ln(1 + x) - ln(1 - x)) / 2
// Огромные x: ln(x) + ln2.

#include "log_data.h"

#define LD pcm_log_data

static inline double tiny(double x)
{
    if ((asu64(x) & 0x7ff0000000000000ull) == 0) {
        force_eval(x * x);
        errno = ERANGE;
    }
    return x;
}

// ln(x) + ln2 для огромных x, парой
static inline double log_2x(double x, double *lo)
{
    double l;
    double h = pcm_log_core(asu64(x), 0, &l);
    double s = h + LD.ln2hi;
    *lo = two_sum_err(h, LD.ln2hi, s) + l + LD.ln2lo;
    return s;
}

double asinh(double x)
{
    uint64_t ax_bits = asu64(x) & 0x7fffffffffffffffull;
    double ax = asf64(ax_bits);
    double h, l;

    if (ax_bits < 0x3e30000000000000ull) // |x| < 2^-28: asinh x = x (неточно)
        return ax_bits ? tiny(x) - x * 0x1p-60 : x;
    if (ax_bits >= 0x7ff0000000000000ull)
        return x + x;
    if (ax >= 0x1p28) {
        h = log_2x(ax, &l);
    } else {
        double s = ax * ax;
        double sl = two_prod_err(ax, ax, s);
        double t = 1.0 + s;
        double tl = two_sum_err(1.0, s, t) + sl;
        double rl, r = sqrt_dd(t, tl, &rl);
        double w = ax + r;
        double wl = two_sum_err(ax, r, w) + rl;
        w = norm(w, &wl);
        h = pcm_log_pair(w, wl, &l);
    }
    double r = h + l;
    return x < 0 ? -r : r;
}

double acosh(double x)
{
    uint64_t ix = asu64(x);
    double h, l;

    if (ix < 0x3ff0000000000000ull || ix >= 0x7ff0000000000000ull) {
        if (x != x || ix == 0x7ff0000000000000ull)
            return x + x;
        return pcm_domain(x); // x < 1, в том числе -inf
    }
    if (x == 1.0)
        return 0.0;
    if (x >= 0x1p28) {
        h = log_2x(x, &l);
    } else {
        double xm1 = x - 1.0; // точно
        double p = x + 1.0;
        double pl = two_sum_err(x, 1.0, p);
        double t = xm1 * p;
        double tl = two_prod_err(xm1, p, t) + xm1 * pl;
        double rl, r = sqrt_dd(t, tl, &rl);
        double w = x + r;
        double wl = two_sum_err(x, r, w) + rl;
        w = norm(w, &wl);
        h = pcm_log_pair(w, wl, &l);
    }
    return h + l;
}

double atanh(double x)
{
    uint64_t ax_bits = asu64(x) & 0x7fffffffffffffffull;
    double ax = asf64(ax_bits);

    if (ax_bits < 0x3e30000000000000ull) // |x| < 2^-28: atanh x = x (неточно)
        return ax_bits ? tiny(x) + x * 0x1p-60 : x;
    if (ax_bits >= 0x3ff0000000000000ull) {
        if (ax_bits == 0x3ff0000000000000ull)
            return pcm_pole(asu64(x) >> 63);
        return pcm_domain(x); // NaN пропускает молча
    }
    double a = 1.0 + ax;
    double al = two_sum_err(1.0, ax, a);
    double b = 1.0 - ax;
    double bl = two_sum_err(1.0, -ax, b);
    double l1, l2;
    double h1 = pcm_log_pair(a, al, &l1);
    double h2 = pcm_log_pair(b, bl, &l2);
    double d = h1 - h2;
    double dl = two_sum_err(h1, -h2, d) + l1 - l2;
    double r = 0.5 * (d + dl);
    return x < 0 ? -r : r;
}

float asinhf(float x)
{
    return pcm_narrowf(asinh(x));
}

float acoshf(float x)
{
    return pcm_narrowf(acosh(x));
}

float atanhf(float x)
{
    return pcm_narrowf(atanh(x));
}
