// «Точные» функции: результат всегда представим (или округляется один раз),
// поэтому только битовая арифметика, без x87 и без двойного округления.
//   fabs copysign sqrt floor ceil trunc round rint nearbyint
//   lrint llrint lround llround modf frexp ldexp scalbn scalbln
//   logb ilogb nextafter nexttoward fdim fmax fmin fmod remainder remquo
//   fma nan — и float-версии.
// fma без аппаратного FMA: произведение точно (Деккер), сумма с округлением
// к нечётному (Болдо-Мельонд), так что округление честное одно.

#include <limits.h>
#include "internal.h"
#include "../include/hosted/fenv.h"

#define SIGN 0x8000000000000000ull
#define ABS 0x7fffffffffffffffull
#define MANT 0x000fffffffffffffull
#define EXP_MASK 0x7ff0000000000000ull

static inline double invalid_flag(void)
{
    volatile double z = 0.0;
    return z / z;
}

double fabs(double x)
{
    return asf64(asu64(x) & ABS);
}

float fabsf(float x)
{
    return asf32(asu32(x) & 0x7fffffff);
}

double copysign(double x, double y)
{
    return asf64((asu64(x) & ABS) | (asu64(y) & SIGN));
}

float copysignf(float x, float y)
{
    return asf32((asu32(x) & 0x7fffffff) | (asu32(y) & 0x80000000));
}

double sqrt(double x)
{
    if (asu64(x) > SIGN) // отрицательное (не -0); NaN pcm_domain пропустит
        return pcm_domain(x);
    return __builtin_sqrt(x);
}

float sqrtf(float x)
{
    if (asu32(x) > 0x80000000u)
        return (float)pcm_domain(x);
    return __builtin_sqrtf(x);
}

// --- округления ------------------------------------------------------------

double trunc(double x)
{
    uint64_t u = asu64(x);
    int e = (int)((u >> 52) & 0x7ff) - 0x3ff;
    if (e >= 52)
        return x; // уже целое, inf, NaN
    if (e < 0)
        return asf64(u & SIGN);
    return asf64(u & ~(MANT >> e));
}

double floor(double x)
{
    double t = trunc(x);
    if (t != x && (asu64(x) & SIGN)) // знак битом: сравнение x < 0 на NaN поднимет FE_INVALID
        return t - 1.0; // t целое, вычитание точное
    return t;
}

double ceil(double x)
{
    double t = trunc(x);
    if (t != x && !(asu64(x) & SIGN))
        return t + 1.0;
    if (t == 0)
        return asf64(asu64(t) | (asu64(x) & SIGN)); // ceil(-0.5) = -0
    return t;
}

double round(double x)
{
    uint64_t u = asu64(x);
    int e = (int)((u >> 52) & 0x7ff) - 0x3ff;
    if (e >= 52)
        return x;
    if (e < -1)
        return asf64(u & SIGN);
    if (e == -1)
        return asf64((u & SIGN) | 0x3ff0000000000000ull); // 0.5 <= |x| < 1 -> ±1
    // добавить половину по модулю, потом отрезать дробь
    uint64_t half = 0x0008000000000000ull >> e;
    u += half;
    u &= ~(MANT >> e);
    return asf64(u);
}

// rint в текущем режиме округления: прибавить и вычесть 2^52 (честно
// поднимает inexact). Знак нуля сохраняем руками.
double rint(double x)
{
    uint64_t u = asu64(x);
    if (((u >> 52) & 0x7ff) >= 0x433)
        return x;
    double big = (u & SIGN) ? -0x1p52 : 0x1p52;
    volatile double t = x + big;
    double r = t - big;
    return asf64((asu64(r) & ABS) | (u & SIGN));
}

double nearbyint(double x)
{
    fexcept_t f;
    fegetexceptflag(&f, FE_INEXACT);
    double r = rint(x);
    fesetexceptflag(&f, FE_INEXACT);
    return r;
}

float truncf(float x) { return (float)trunc(x); }
float floorf(float x) { return (float)floor(x); }
float ceilf(float x) { return (float)ceil(x); }
float roundf(float x) { return (float)round(x); }

float rintf(float x)
{
    uint32_t u = asu32(x);
    if (((u >> 23) & 0xff) >= 0x96)
        return x;
    float big = (u & 0x80000000) ? -0x1p23f : 0x1p23f;
    volatile float t = x + big;
    float r = t - big;
    return asf32((asu32(r) & 0x7fffffff) | (u & 0x80000000));
}

float nearbyintf(float x)
{
    fexcept_t f;
    fegetexceptflag(&f, FE_INEXACT);
    float r = rintf(x);
    fesetexceptflag(&f, FE_INEXACT);
    return r;
}

// Целое вне диапазона long: FE_INVALID и «неопределённое» значение, как у
// cvtsd2si. Проверяем руками: в C такое приведение — UB.
static long to_long(double r)
{
    if (!(r >= -0x1p63 && r < 0x1p63)) {
        force_eval(invalid_flag());
        return LONG_MIN;
    }
    return (long)r;
}

long lrint(double x) { return to_long(rint(x)); }
long long llrint(double x) { return to_long(rint(x)); }
long lround(double x) { return to_long(round(x)); }
long long llround(double x) { return to_long(round(x)); }
long lrintf(float x) { return to_long(rintf(x)); }
long long llrintf(float x) { return to_long(rintf(x)); }
long lroundf(float x) { return to_long(roundf(x)); }
long long llroundf(float x) { return to_long(roundf(x)); }

// --- разбор числа ---------------------------------------------------------

double modf(double x, double *ip)
{
    uint64_t u = asu64(x);
    if ((u & ABS) > EXP_MASK) { // NaN
        *ip = x;
        return x;
    }
    double t = trunc(x);
    *ip = t;
    if ((u & ABS) == EXP_MASK)
        return asf64(u & SIGN); // modf(±inf) = ±0
    return asf64((asu64(x - t) & ABS) | (u & SIGN));
}

float modff(float x, float *ip)
{
    double i;
    double f = modf(x, &i);
    *ip = (float)i;
    return (float)f;
}

double frexp(double x, int *e)
{
    uint64_t u = asu64(x);
    int ee = (int)((u >> 52) & 0x7ff);
    if (ee == 0x7ff || (u & ABS) == 0) {
        *e = 0;
        return x;
    }
    if (ee == 0) { // субнормаль: поднимаем на 2^64 точно
        x *= 0x1p64;
        u = asu64(x);
        ee = (int)((u >> 52) & 0x7ff) - 64;
    }
    *e = ee - 0x3fe;
    return asf64((u & ~EXP_MASK) | 0x3fe0000000000000ull);
}

float frexpf(float x, int *e)
{
    return (float)frexp(x, e);
}

// x * 2^n с одним округлением. Множители 2^1023 и 2^-969 (= 2^-1022 * 2^53)
// по пути округлений не вносят: до последнего шага число остаётся нормальным.
// Теряются ли биты x при умножении на 2^n, если ответ в субнормалях
static int scalb_lost(double x, int n)
{
    uint64_t u = asu64(x) & ABS;
    int be = (int)(u >> 52);
    uint64_t m = u & MANT;
    long e; // x = m * 2^e
    if (be == 0) {
        e = -1074;
    } else {
        m |= 1ull << 52;
        e = be - 1075;
    }
    long drop = -1074 - (e + n); // столько младших бит уходит за 2^-1074
    if (drop <= 0)
        return 0;
    if (drop >= 64)
        return 1;
    return (m & ((1ull << drop) - 1)) != 0;
}

double scalbn(double x, int n)
{
    if (x == 0 || (asu64(x) & EXP_MASK) == EXP_MASK)
        return x + x;
    int n0 = n;
    double y = x;
    if (n > 1023) {
        y *= 0x1p1023;
        n -= 1023;
        if (n > 1023) {
            y *= 0x1p1023;
            n -= 1023;
            if (n > 1023)
                n = 1023;
        }
    } else if (n < -1022) {
        y *= 0x1p-969;
        n += 969;
        if (n < -1022) {
            y *= 0x1p-969;
            n += 969;
            if (n < -1022)
                n = -1022;
        }
    }
    double r = y * asf64((uint64_t)(0x3ff + n) << 52);
    uint64_t ar = asu64(r) & ABS;
    if (ar == EXP_MASK || ((ar & EXP_MASK) == 0 && scalb_lost(x, n0)))
        errno = ERANGE; // переполнение или субнормаль/ноль с потерей битов
    return r;
}

double ldexp(double x, int n)
{
    return scalbn(x, n);
}

double scalbln(double x, long n)
{
    if (n > INT_MAX)
        n = INT_MAX;
    if (n < INT_MIN)
        n = INT_MIN;
    return scalbn(x, (int)n);
}

float scalbnf(float x, int n)
{
    if (n > 400)
        n = 400;
    if (n < -400)
        n = -400;
    return pcm_narrowf(scalbn(x, n)); // в double точно, сужение — одно округление
}

float ldexpf(float x, int n)
{
    return scalbnf(x, n);
}

float scalblnf(float x, long n)
{
    return scalbnf(x, n > 400 ? 400 : n < -400 ? -400 : (int)n);
}

double logb(double x)
{
    uint64_t u = asu64(x) & ABS;
    if (u == 0)
        return pcm_pole(1);
    if (u >= EXP_MASK)
        return x * x; // inf -> +inf, NaN -> NaN
    int e = (int)(u >> 52);
    if (e == 0)
        return (double)(-1011 - __builtin_clzll(u)); // субнормаль
    return (double)(e - 0x3ff);
}

float logbf(float x)
{
    return (float)logb(x);
}

int ilogb(double x)
{
    uint64_t u = asu64(x) & ABS;
    if (u == 0 || u >= EXP_MASK) {
        force_eval(invalid_flag());
        errno = EDOM;
        return u == 0 ? FP_ILOGB0 : u == EXP_MASK ? INT_MAX : FP_ILOGBNAN;
    }
    int e = (int)(u >> 52);
    if (e == 0)
        return -1011 - __builtin_clzll(u);
    return e - 0x3ff;
}

int ilogbf(float x)
{
    return ilogb(x);
}

// --- соседи и сравнения ---------------------------------------------------

double nextafter(double x, double y)
{
    if (x != x || y != y)
        return x + y;
    if (x == y)
        return y;
    uint64_t u = asu64(x);
    if ((u & ABS) == 0)
        u = (asu64(y) & SIGN) | 1;
    else if ((x < y) == !(u & SIGN))
        u++;
    else
        u--;
    double r = asf64(u);
    uint64_t e = u & EXP_MASK;
    if (e == EXP_MASK) {
        force_eval(x * x * 0x1p1023); // overflow + inexact
        errno = ERANGE;
    } else if (e == 0) {
        force_eval(r * r + 0x1p-1022 * 0x1p-1022); // underflow + inexact
        errno = ERANGE;
    }
    return r;
}

double nexttoward(double x, long double y)
{
    if (y != y)
        return x + (double)y;
    if ((long double)x == y)
        return (double)y;
    return nextafter(x, (long double)x < y ? INFINITY : -INFINITY);
}

float nextafterf(float x, float y)
{
    if (x != x || y != y)
        return x + y;
    if (x == y)
        return y;
    uint32_t u = asu32(x);
    if ((u & 0x7fffffff) == 0)
        u = (asu32(y) & 0x80000000) | 1;
    else if ((x < y) == !(u & 0x80000000))
        u++;
    else
        u--;
    float r = asf32(u);
    uint32_t e = u & 0x7f800000;
    if (e == 0x7f800000) {
        force_eval(x * x * 0x1p1023);
        errno = ERANGE;
    } else if (e == 0) {
        volatile float t = r * r + 0x1p-126f * 0x1p-126f;
        (void)t;
        errno = ERANGE;
    }
    return r;
}

float nexttowardf(float x, long double y)
{
    if (y != y)
        return x + (float)y;
    if ((long double)x == y)
        return (float)y;
    return nextafterf(x, (long double)x < y ? INFINITY : -INFINITY);
}

double fdim(double x, double y)
{
    if (x != x || y != y)
        return x + y;
    if (!(x > y))
        return 0.0;
    double r = x - y;
    if ((asu64(r) & ABS) == EXP_MASK)
        errno = ERANGE;
    return r;
}

float fdimf(float x, float y)
{
    if (x != x || y != y)
        return x + y;
    if (!(x > y))
        return 0.0f;
    return pcm_narrowf((double)x - (double)y);
}

double fmax(double x, double y)
{
    if (x != x)
        return y;
    if (y != y)
        return x;
    if (x == y) // +0 больше -0
        return (asu64(x) & SIGN) ? y : x;
    return x > y ? x : y;
}

double fmin(double x, double y)
{
    if (x != x)
        return y;
    if (y != y)
        return x;
    if (x == y)
        return (asu64(x) & SIGN) ? x : y;
    return x < y ? x : y;
}

float fmaxf(float x, float y) { return (float)fmax(x, y); }
float fminf(float x, float y) { return (float)fmin(x, y); }

// --- остаток --------------------------------------------------------------

// |x| и |y| в целые мантиссы. Остаток точен всегда: делим столбиком.
// *quo — младшие биты частного (для remquo), mode 1 — remainder.
static double rem_core(double x, double y, int *quo, int mode)
{
    uint64_t ux = asu64(x), uy = asu64(y);
    uint64_t sx = ux & SIGN;
    int qsign = (int)((ux ^ uy) >> 63);
    ux &= ABS;
    uy &= ABS;
    *quo = 0;

    if (ux > EXP_MASK || uy > EXP_MASK)
        return x + y;
    if (uy == 0 || ux == EXP_MASK)
        return pcm_domain(x * y);
    if (uy == EXP_MASK || ux == 0)
        return x;

    int ex = (int)(ux >> 52), ey = (int)(uy >> 52);
    uint64_t mx = ux & MANT, my = uy & MANT;
    if (ex == 0) { // нормализуем субнормали
        int sh = __builtin_clzll(mx) - 11;
        mx <<= sh;
        ex = 1 - sh;
    } else {
        mx |= 1ull << 52;
    }
    if (ey == 0) {
        int sh = __builtin_clzll(my) - 11;
        my <<= sh;
        ey = 1 - sh;
    } else {
        my |= 1ull << 52;
    }

    uint32_t q = 0;
    if (ex < ey) {
        // |x| < |y|: fmod — сам x; remainder — x, если |x| <= |y|/2
        // (при равенстве частное 0.5 округляется к чётному 0)
        if (!mode || ex < ey - 1 || mx <= my)
            return x;
        mx = (my << 1) - mx; // |y| - |x| в единицах x
        sx ^= SIGN;
        q = 1;
        goto build;
    }
    for (; ex > ey; ex--) {
        if (mx >= my) {
            mx -= my;
            q++;
        }
        mx <<= 1;
        q <<= 1;
    }
    if (mx >= my) {
        mx -= my;
        q++;
    }
    if (mode) { // к ближайшему, при равенстве — к чётному частному
        uint64_t m2 = mx << 1;
        if (m2 > my || (m2 == my && (q & 1))) {
            mx = my - mx;
            sx ^= SIGN;
            q++;
        }
    }
build:
    *quo = (int)(q & 0x7fffffff);
    if (qsign)
        *quo = -*quo;
    if (mx == 0)
        return asf64(sx);
    while (mx < (1ull << 52)) {
        mx <<= 1;
        ex--;
    }
    if (ex <= 0) { // субнормаль: сдвиг точный, остаток меньше |y|
        mx >>= 1 - ex;
        return asf64(sx | mx);
    }
    return asf64(sx | ((uint64_t)ex << 52) | (mx & MANT));
}

double fmod(double x, double y)
{
    int q;
    return rem_core(x, y, &q, 0);
}

double remainder(double x, double y)
{
    int q;
    return rem_core(x, y, &q, 1);
}

double remquo(double x, double y, int *quo)
{
    return rem_core(x, y, quo, 1);
}

float fmodf(float x, float y) { return (float)fmod(x, y); }
float remainderf(float x, float y) { return (float)remainder(x, y); }
float remquof(float x, float y, int *quo) { return (float)remquo(x, y, quo); }

// --- fma -------------------------------------------------------------------

double fma(double a, double b, double c)
{
    uint64_t ua = asu64(a) & ABS, ub = asu64(b) & ABS, uc = asu64(c) & ABS;

    if (ua > EXP_MASK || ub > EXP_MASK || uc > EXP_MASK)
        return a * b + c;
    if (ua == EXP_MASK || ub == EXP_MASK || ua == 0 || ub == 0 || uc == EXP_MASK) {
        // произведение точное (0 или inf), сумма округляется один раз
        double p = a * b;
        if (p != p) { // inf * 0: FE_INVALID уже поднят умножением
            errno = EDOM;
            return p + c;
        }
        double r = p + c;
        if (r != r)
            errno = EDOM;
        return r;
    }

    // Порядки a и b уводим к [1, 2): произведение в [1, 4), Деккер точен.
    int ea, eb;
    double fa = frexp(a, &ea) * 2.0, fb = frexp(b, &eb) * 2.0;
    int e = ea + eb - 2; // a*b = fa*fb*2^e
    double ph = fa * fb;
    double pl = two_prod_err(fa, fb, ph);

    int ec;
    if (uc == 0) {
        ec = INT_MIN;
    } else {
        frexp(c, &ec);
    }
    double cs;
    if (uc == 0) {
        cs = c;
    } else if (ec - 1 < e - 110) {
        // c ничтожно мало: важен только знак (как «прилипший» бит)
        cs = copysign(0x1p-200, c);
    } else if (ec - 1 > e + 110) {
        return c + a * b; // произведение ниже половины ULP у c
    } else {
        cs = scalbn(c, -e); // точно: порядки близки
    }

    double th = cs + ph;
    double tl = two_sum_err(cs, ph, th);
    double v = add_odd(tl, pl);

    // результат станет субнормалью — сначала к нечётному на 53 битах,
    // потом масштаб округлит один раз до нужной сетки
    int er;
    double rs = th + v;
    if (rs == 0) {
        if (th == 0 && v == 0)
            return a * b + c; // точный ноль: знак как у обычной суммы
        return scalbn(rs, e);
    }
    frexp(rs, &er);
    if (er - 1 + e < -1022)
        rs = add_odd(th, v);
    return scalbn(rs, e);
}

float fmaf(float a, float b, float c)
{
    double p = (double)a * b; // точно: 24 + 24 бит
    if (c != c || a != a || b != b)
        return (float)(p + c);
    if (p != p) {
        errno = EDOM;
        return (float)(p + c);
    }
    double s = add_odd(p, c);
    if (s != s) {
        errno = EDOM;
        return (float)s;
    }
    return pcm_narrowf(s);
}

// --- nan -------------------------------------------------------------------

static uint64_t parse_payload(const char *s)
{
    uint64_t v = 0;
    int base = 10;
    if (!s)
        return 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        base = 16;
        s += 2;
    } else if (s[0] == '0') {
        base = 8;
    }
    for (; *s; s++) {
        int d;
        if (*s >= '0' && *s <= '9')
            d = *s - '0';
        else if (*s >= 'a' && *s <= 'f')
            d = *s - 'a' + 10;
        else if (*s >= 'A' && *s <= 'F')
            d = *s - 'A' + 10;
        else
            return 0; // не число — пустой payload, как в glibc
        if (d >= base)
            return 0;
        v = v * base + d;
    }
    return v;
}

double nan(const char *tag)
{
    return asf64(0x7ff8000000000000ull | (parse_payload(tag) & 0x0007ffffffffffffull));
}

float nanf(const char *tag)
{
    return asf32(0x7fc00000u | (uint32_t)(parse_payload(tag) & 0x003fffff));
}
