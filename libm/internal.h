// PureC libm: общая кухня для всех функций. Битовый доступ к числам,
// ошибки (errno + FE-флаги разом, как math_errhandling = MATH_ERRNO |
// MATH_ERREXCEPT) и сужение double -> float без потери errno.

#ifndef PC_LIBM_INTERNAL_H
#define PC_LIBM_INTERNAL_H

#include <stdint.h>
#include "../include/hosted/errno.h"
#include "../include/hosted/math.h"

#define PCM_HIDDEN __attribute__((visibility("hidden")))

static inline uint64_t asu64(double x)
{
    union { double d; uint64_t u; } v = { x };
    return v.u;
}

static inline double asf64(uint64_t u)
{
    union { uint64_t u; double d; } v = { u };
    return v.d;
}

static inline uint32_t asu32(float x)
{
    union { float f; uint32_t u; } v = { x };
    return v.u;
}

static inline float asf32(uint32_t u)
{
    union { uint32_t u; float f; } v = { u };
    return v.f;
}

// Компилятор любит выкидывать «бесполезные» вычисления, а нам они нужны
// ради флагов. volatile — и хрен он что выкинет.
static inline void force_eval(double x)
{
    volatile double y = x;
    (void)y;
}

// Безошибочные операции (без FMA, по Деккеру): a + b = s + err точно,
// a * b = p + err точно. Нужны везде, где double-а мало на промежуточный
// результат.
static inline double two_sum_err(double a, double b, double s)
{
    double bb = s - a;
    return (a - (s - bb)) + (b - bb);
}

static inline double split_hi(double a)
{
    double t = a * 134217729.0; // 2^27 + 1
    return t - (t - a);
}

static inline double two_prod_err(double a, double b, double p)
{
    double ah = split_hi(a), al = a - ah;
    double bh = split_hi(b), bl = b - bh;
    return ((ah * bh - p) + ah * bl + al * bh) + al * bl;
}

static inline double fsqrt(double x)
{
    return __builtin_sqrt(x);
}

// a/b парами: (ah + al) / (bh + bl) = q + *ql
static inline double div_dd(double ah, double al, double bh, double bl, double *ql)
{
    double q = ah / bh;
    double p = q * bh;
    *ql = (((ah - p) - two_prod_err(q, bh, p)) + al - q * bl) / bh;
    return q;
}

// Пара как одно число: |lo| <= ulp(hi)/2. Без этого старшая часть врёт на
// 2^-30 и больше, а полиномы и корни считаются только по ней.
static inline double norm(double h, double *l)
{
    double s = h + *l;
    *l = *l - (s - h);
    return s;
}

// sqrt(ah + al) = r + *rl
static inline double sqrt_dd(double ah, double al, double *rl)
{
    ah = norm(ah, &al);
    double r = fsqrt(ah);
    double p = r * r;
    *rl = (((ah - p) - two_prod_err(r, r, p)) + al) / (2.0 * r);
    return r;
}

// a + b с округлением к нечётному: если что-то потерялось, младший бит
// результата выставляется в 1. Дальнейшее округление до меньшей точности
// тогда даёт ровно то же, что одно округление сразу.
static inline double add_odd(double a, double b)
{
    double s = a + b;
    double e = two_sum_err(a, b, s);
    uint64_t u = asu64(s);
    if (e != 0 && !(u & 1)) {
        if ((e > 0) == (s > 0))
            u++;
        else
            u--;
        s = asf64(u);
    }
    return s;
}

// Все возвращают готовый результат, так что пишется просто
// `return pcm_overflow(sign);`. sign != 0 значит отрицательный.
PCM_HIDDEN double pcm_domain(double x);      // NaN, FE_INVALID, EDOM (NaN на входе пропускает молча)
PCM_HIDDEN double pcm_pole(uint32_t sign);   // ±inf, FE_DIVBYZERO, ERANGE
PCM_HIDDEN double pcm_overflow(uint32_t sign);  // ±inf, FE_OVERFLOW, ERANGE
PCM_HIDDEN double pcm_underflow(uint32_t sign); // ±0, FE_UNDERFLOW, ERANGE
PCM_HIDDEN double pcm_check_tiny(double y);  // ERANGE, если y субнормаль или 0

// double -> float с правильными errno: переполнение/антипереполнение,
// случившиеся именно при сужении, иначе потерялись бы.
PCM_HIDDEN float pcm_narrowf(double y);

#endif
