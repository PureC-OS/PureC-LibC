// sin, cos, tan. Сначала редукция: x = n*pi/2 + r, |r| <= ~pi/4, r — пара
// double (rh + rl), чтобы не терять точность у кратных pi/2.
//   |x| < pi/4      — r = x
//   |x| < 2^20      — Коди-Уэйт: pi/2 тремя кусками, первые два по 33 бита
//   дальше          — Пэйн-Ханек: x*2/pi в целых числах по 64-битным
//                     словам битов 2/pi, нужное окно в 192 бита
// Потом ядра sin/cos на |r| <= pi/4 рядом Тейлора до r^19/r^20 и одно
// округление в конце. tan — деление пар.

#include "trig_data.h"

#define D pcm_trig_data

// sin(r) = r - r^3 * (S0 + S1 s + ...), s = r^2
#define S0 0x1.5555555555555p-3
#define S1 -0x1.1111111111111p-7
#define S2 0x1.a01a01a01a01ap-13
#define S3 -0x1.71de3a556c734p-19
#define S4 0x1.ae64567f544e4p-26
#define S5 -0x1.6124613a86d09p-33
#define S6 0x1.ae7f3e733b81fp-41
#define S7 -0x1.952c77030ad4ap-49
#define S8 0x1.2f49b46814157p-57
// cos(r) = 1 - s/2 + s^2 * (K0 + K1 s + ...)
#define K0 0x1.5555555555555p-5
#define K1 -0x1.6c16c16c16c17p-10
#define K2 0x1.a01a01a01a01ap-16
#define K3 -0x1.27e4fb7789f5cp-22
#define K4 0x1.1eed8eff8d898p-29
#define K5 -0x1.93974a8c07c9dp-37
#define K6 0x1.ae7f3e733b81fp-45
#define K7 -0x1.6827863b97d97p-53
#define K8 0x1.e542ba4020225p-62

typedef unsigned __int128 u128;

// Пэйн-Ханек для |x| >= 2^20. Возвращает n mod 4, r = *rh + *rl.
static int reduce_large(double ax, double *rh, double *rl)
{
    uint64_t ix = asu64(ax);
    int e = (int)(ix >> 52) - 1075;           // ax = M * 2^e
    uint64_t m = (ix & 0x000fffffffffffffull) | 0x0010000000000000ull;

    // Окно 192 бита 2/pi с позиции p: всё, что левее, даёт кратное 4.
    int p = e - 2 + 128;
    int w = p >> 6, sh = p & 63;
    uint64_t win[3];
    for (int i = 0; i < 3; i++) {
        uint64_t a = D.twoopi[w + i], b = D.twoopi[w + i + 1];
        win[i] = sh ? (a << sh) | (b >> (64 - sh)) : a;
    }

    // M * окно, 245 бит; целая часть x*2/pi начинается с бита 190.
    u128 p2 = (u128)m * win[2];
    u128 p1 = (u128)m * win[1] + (uint64_t)(p2 >> 64);
    u128 p0 = (u128)m * win[0] + (uint64_t)(p1 >> 64);
    uint64_t r0 = (uint64_t)p2, r1 = (uint64_t)p1, r2 = (uint64_t)p0;

    int n = (int)(r2 >> 62);
    // дробь: биты 189..62 -> 128 бит
    u128 f = ((u128)((r2 << 2) | (r1 >> 62)) << 64) | ((r1 << 2) | (r0 >> 62));
    int neg = 0;
    if (f >> 127) { // дробь >= 1/2: к ближайшему n, остаток отрицательный
        n++;
        f = -f;
        neg = 1;
    }
    if (f == 0) {
        *rh = *rl = 0.0;
        return n & 3;
    }
    int lz = (f >> 64) ? __builtin_clzll((uint64_t)(f >> 64)) : 64 + __builtin_clzll((uint64_t)f);
    f <<= lz;
    uint64_t hw = (uint64_t)(f >> 64), lw = (uint64_t)f;
    double d1 = (double)(hw >> 11) * asf64((uint64_t)(1023 - 53 - lz) << 52);
    double d2 = (double)((hw << 53) | (lw >> 11)) * asf64((uint64_t)(1023 - 117 - lz) << 52);

    // r = дробь * pi/2
    double h = d1 * D.pio2_hi;
    double l = two_prod_err(d1, D.pio2_hi, h) + d1 * D.pio2_lo + d2 * D.pio2_hi;
    double s = h + l;
    l = l - (s - h);
    *rh = neg ? -s : s;
    *rl = neg ? -l : l;
    return n & 3;
}

// x = n*pi/2 + rh + rl. Только для конечных |x| >= pi/4.
static int reduce(double x, double *rh, double *rl)
{
    double ax = x < 0 ? -x : x;
    int n;
    if (ax < 0x1p20) {
        double nd = (ax * D.invpio2 + 0x1.8p52) - 0x1.8p52; // к ближайшему целому
        double r = ax - nd * D.pio2_1;           // точно
        double t = nd * D.pio2_2;                // точно
        double a = r - t;
        double ea = two_sum_err(r, -t, a);
        double u = nd * D.pio2_3;
        double eu = two_prod_err(nd, D.pio2_3, u);
        double b = a - u;
        double eb = two_sum_err(a, -u, b);
        double lo = ea + eb - eu - nd * D.pio2_3lo;
        double h = b + lo;
        *rh = h;
        *rl = lo - (h - b);
        n = (int)nd & 3;
    } else {
        n = reduce_large(ax, rh, rl);
    }
    if (x < 0) {
        *rh = -*rh;
        *rl = -*rl;
        n = -n & 3;
    }
    return n;
}

#define S0LO 0x1.5555555555555p-57 // 1/6 - S0
#define K0LO 0x1.5555555555555p-59 // 1/24 - K0

// sin(rh + rl) = hi + *lo, |rh| <= ~pi/4. Главный член r^3/6 (до 0.08 от
// ответа) считаем точно, остальное — обычной арифметикой.
static inline double sin_dd(double rh, double rl, double *lo)
{
    double s = rh * rh;
    double sl = two_prod_err(rh, rh, s);
    double r3 = rh * s;
    double r3l = two_prod_err(rh, s, r3) + rh * sl;
    double t = r3 * S0;
    double tl = two_prod_err(r3, S0, t) + r3l * S0 + r3 * S0LO;
    double q = S1 + s * (S2 + s * S3) + s * s * s * (S4 + s * (S5 + s * (S6 + s * (S7 + s * S8))));
    double h = rh - t;
    double e = two_sum_err(rh, -t, h);
    *lo = e - tl - r3 * s * q + rl * (1.0 - 0.5 * s);
    return h;
}

// cos(rh + rl) = hi + *lo. Точно: 1 - r^2/2 и r^4/24.
static inline double cos_dd(double rh, double rl, double *lo)
{
    double s = rh * rh;
    double sl = two_prod_err(rh, rh, s);
    double hz = 0.5 * s;
    double w = 1.0 - hz;
    double corr = (1.0 - w) - hz; // точно
    double s2 = s * s;
    double s2l = two_prod_err(s, s, s2) + 2.0 * s * sl;
    double u = s2 * K0;
    double ul = two_prod_err(s2, K0, u) + s2l * K0 + s2 * K0LO;
    double q = K1 + s * (K2 + s * K3) + s * s * s * (K4 + s * (K5 + s * (K6 + s * (K7 + s * K8))));
    double h = w + u;
    double e = two_sum_err(w, u, h);
    *lo = e + corr - 0.5 * sl + ul + s2 * s * q - rh * rl;
    return h;
}

static inline double tiny(double x)
{
    if ((asu64(x) & 0x7ff0000000000000ull) == 0 && x != 0) {
        force_eval(x * x);
        errno = ERANGE;
    }
    return x;
}

double sin(double x)
{
    uint64_t ax = asu64(x) & 0x7fffffffffffffffull;
    double rh, rl, h, l;
    int n = 0;

    if (ax < 0x3e40000000000000ull) // |x| < 2^-27: sin x = x (неточно)
        return ax ? tiny(x) - x * 0x1p-60 : x;
    if (ax >= 0x7ff0000000000000ull)
        return pcm_domain(x);
    if (ax < 0x3fe921fb54442d18ull) {
        rh = x;
        rl = 0.0;
    } else {
        n = reduce(x, &rh, &rl);
    }
    if (n & 1)
        h = cos_dd(rh, rl, &l);
    else
        h = sin_dd(rh, rl, &l);
    double r = h + l;
    return (n & 2) ? -r : r;
}

double cos(double x)
{
    uint64_t ax = asu64(x) & 0x7fffffffffffffffull;
    double rh, rl, h, l;
    int n = 0;

    if (ax < 0x3e40000000000000ull) // |x| < 2^-27: cos x = 1 (неточно)
        return 1.0 - 0x1p-60 * (ax != 0);
    if (ax >= 0x7ff0000000000000ull)
        return pcm_domain(x);
    if (ax < 0x3fe921fb54442d18ull) {
        rh = x;
        rl = 0.0;
    } else {
        n = reduce(x, &rh, &rl);
    }
    if (n & 1)
        h = sin_dd(rh, rl, &l);
    else
        h = cos_dd(rh, rl, &l);
    double r = h + l;
    return ((n + 1) & 2) ? -r : r;
}

double tan(double x)
{
    uint64_t ax = asu64(x) & 0x7fffffffffffffffull;
    double rh, rl, sh, sl, ch, cl;
    int n = 0;

    if (ax < 0x3e40000000000000ull) // |x| < 2^-27: tan x = x (неточно)
        return ax ? tiny(x) + x * 0x1p-60 : x;
    if (ax >= 0x7ff0000000000000ull)
        return pcm_domain(x);
    if (ax < 0x3fe921fb54442d18ull) {
        rh = x;
        rl = 0.0;
    } else {
        n = reduce(x, &rh, &rl);
    }
    sh = sin_dd(rh, rl, &sl);
    ch = cos_dd(rh, rl, &cl);
    if (n & 1) { // tan = -cos/sin
        double t = sh, tl = sl;
        sh = -ch;
        sl = -cl;
        ch = t;
        cl = tl;
    }
    // (sh + sl) / (ch + cl), пары сначала нормализуем
    double a = sh + sl, al = sl - (a - sh);
    double b = ch + cl, bl = cl - (b - ch);
    double q = a / b;
    double p = q * b;
    double pe = two_prod_err(q, b, p);
    return q + (((a - p) - pe) + al - q * bl) / b;
}

float sinf(float x)
{
    return pcm_narrowf(sin(x));
}

float cosf(float x)
{
    return pcm_narrowf(cos(x));
}

float tanf(float x)
{
    return pcm_narrowf(tan(x));
}
