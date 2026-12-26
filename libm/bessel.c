#include "../include/hosted/math.h"

#define EULER_GAMMA 0.57721566490153286061
#define TWO_OVER_PI 0.63661977236758134308
#define SQRT_HALF 0.70710678118654752440
#define SPLIT 25.0
#define TERMS 90
#define BIG 0x1p500

// J_0..J_{TERMS-1} при 0 < x < SPLIT: рекуррентность Миллера сверху вниз,
// нормировка через J_0 + 2*(J_2 + J_4 + ...) = 1.
static void miller(double x, double *j)
{
    double next = 0, cur = 0x1p-500, sum = 0;
    for (int k = TERMS - 1; k >= 0; k--) {
        j[k] = cur;
        if (!(k & 1))
            sum += k ? 2 * cur : cur;
        double prev = 2 * k / x * cur - next;
        next = cur;
        cur = prev;
        if (fabs(cur) > BIG) {
            cur *= 1 / BIG;
            next *= 1 / BIG;
            sum *= 1 / BIG;
            for (int i = k; i < TERMS; i++)
                j[i] *= 1 / BIG;
        }
    }
    for (int k = 0; k < TERMS; k++)
        j[k] /= sum;
}

// Асимптотика Ханкеля для порядка 0 или 1, x >= SPLIT.
static void hankel(int order, double x, double *jv, double *yv)
{
    double mu = 4.0 * order * order, term = 1, p = 1, q = 0;
    for (int k = 1; k < 60; k++) {
        double odd = 2 * k - 1;
        double grown = term * ((mu - odd * odd) / (k * 8.0) / x);
        if (fabs(grown) >= fabs(term) || fabs(grown) < 0x1p-60)
            break;
        term = grown;
        double value = (k & 2) ? -term : term;
        if (k & 1)
            q += value;
        else
            p += value;
    }
    double s = sin(x), c = cos(x), cosine, sine;
    if (order) {
        cosine = (s - c) * SQRT_HALF;
        sine = -(s + c) * SQRT_HALF;
    } else {
        cosine = (c + s) * SQRT_HALF;
        sine = (s - c) * SQRT_HALF;
    }
    double scale = sqrt(TWO_OVER_PI) / sqrt(x);
    *jv = scale * (p * cosine - q * sine);
    *yv = scale * (p * sine + q * cosine);
}

double j0(double x)
{
    if (isnan(x))
        return x;
    x = fabs(x);
    if (isinf(x))
        return 0;
    if (x < 0x1p-13)
        return 1 - x * x / 4;
    double j[TERMS], y;
    if (x < SPLIT) {
        miller(x, j);
        return j[0];
    }
    hankel(0, x, j, &y);
    return j[0];
}

double j1(double x)
{
    if (isnan(x))
        return x;
    double a = fabs(x), j[TERMS], y, r;
    if (isinf(x))
        return copysign(0, x);
    if (a < 0x1p-13)
        return x / 2 * (1 - x * x / 8);
    if (a < SPLIT) {
        miller(a, j);
        r = j[1];
    } else {
        hankel(1, a, &r, &y);
    }
    return x < 0 ? -r : r;
}

// Y при x <= 0 и нечисле: общие для всех порядков ответы.
static int y_special(double x, double *out)
{
    if (isnan(x))
        *out = x;
    else if (x < 0)
        *out = (x - x) / (x - x) + 0.0 / 0.0;
    else if (x == 0)
        *out = -1 / fabs(x);
    else if (isinf(x))
        *out = 0;
    else
        return 0;
    return 1;
}

double y0(double x)
{
    double r, j[TERMS];
    if (y_special(x, &r))
        return r;
    if (x >= SPLIT) {
        hankel(0, x, j, &r);
        return r;
    }
    if (x < 0x1p-27)
        return TWO_OVER_PI * (log(x / 2) + EULER_GAMMA);
    miller(x, j);
    double sum = 0;
    for (int k = (TERMS - 1) / 2; k >= 1; k--)
        sum += ((k & 1) ? -j[2 * k] : j[2 * k]) / k;
    return TWO_OVER_PI * ((log(x / 2) + EULER_GAMMA) * j[0] - 2 * sum);
}

double y1(double x)
{
    double r, j[TERMS];
    if (y_special(x, &r))
        return r;
    if (x >= SPLIT) {
        hankel(1, x, j, &r);
        return r;
    }
    if (x < 0x1p-27)
        return -TWO_OVER_PI / x;
    miller(x, j);
    double sum = 0;
    for (int k = (TERMS - 2) / 2; k >= 1; k--) {
        double term = (2 * k + 1) * j[2 * k + 1] / ((double)k * (k + 1));
        sum += (k & 1) ? -term : term;
    }
    return TWO_OVER_PI * ((log(x / 2) + EULER_GAMMA - 1) * j[1] - j[0] / x - sum);
}

double jn(int n, double x)
{
    if (isnan(x))
        return x;
    int negative = 0;
    unsigned order = n < 0 ? 0u - (unsigned)n : (unsigned)n;
    if (order & 1)
        negative = (n < 0) != (x < 0);
    x = fabs(x);
    if (order == 0)
        return j0(x);
    if (order == 1)
        return negative ? -j1(x) : j1(x);
    if (x == 0 || isinf(x))
        return negative ? -0.0 : 0.0;
    double low = j0(x), high = j1(x);
    if (order <= x) {
        for (unsigned k = 1; k < order; k++) {
            double up = 2.0 * k / x * high - low;
            low = high;
            high = up;
        }
        return negative ? -high : high;
    }
    // Порядок больше аргумента: вверх неустойчиво. Отношения J_k/J_{k-1}
    // цепной дробью сверху вниз, затем перемножаем от J_0 или J_1.
    double start = order + 40 + 12 * cbrt(order);
    double ratio = 0, product = 1, base_ratio = 0;
    for (double k = start; k > 1; k -= 1) {
        ratio = 1 / (2 * k / x - ratio);
        if (k <= order) {
            product *= ratio;
            if (product == 0)
                break;
        }
    }
    base_ratio = 1 / (2 / x - ratio);
    // Берём то из J_0 и J_1, что дальше от нуля.
    double r = fabs(low) > fabs(high) ? low * base_ratio * product : high * product;
    return negative ? -r : r;
}

double yn(int n, double x)
{
    unsigned order = n < 0 ? 0u - (unsigned)n : (unsigned)n;
    int negative = n < 0 && (order & 1);
    double r;
    if (y_special(x, &r))
        return negative ? -r : r;
    double low = y0(x), high = y1(x);
    if (order == 0)
        return low;
    for (unsigned k = 1; k < order && !isinf(high); k++) {
        double up = 2.0 * k / x * high - low;
        low = high;
        high = up;
    }
    return negative ? -high : high;
}
