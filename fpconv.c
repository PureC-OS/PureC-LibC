#include "fpconv.h"
#include "include/hosted/errno.h"
#include "include/hosted/stdlib.h"
#include "include/hosted/string.h"
#include <stdint.h>

#define BILLION 1000000000u

union extended {
    long double value;
    struct {
        uint64_t mantissa;
        uint16_t sign_exponent;
    } part;
};

/* ---- двоичное в десятичное ---- */

static size_t multiply_small(uint32_t *limbs, size_t count, uint32_t factor)
{
    uint64_t carry = 0;
    for (size_t i = 0; i < count; i++) {
        uint64_t product = (uint64_t)limbs[i] * factor + carry;
        limbs[i] = (uint32_t)(product % BILLION);
        carry = product / BILLION;
    }
    while (carry) {
        limbs[count++] = (uint32_t)(carry % BILLION);
        carry /= BILLION;
    }
    return count;
}

/* mantissa * 2^e при e < 0 это mantissa * 5^-e / 10^-e, поэтому хватает одних умножений. */
void pc_fp_digits(long double value, struct pc_decimal *out)
{
    union extended bits = {.value = value};
    uint64_t mantissa = bits.part.mantissa;
    int exponent = bits.part.sign_exponent & 0x7FFF;
    out->count = 0;
    out->point = 1;
    if (!mantissa)
        return;
    exponent = (exponent ? exponent : 1) - 16383 - 63;
    int zeros = __builtin_ctzll(mantissa);
    mantissa >>= zeros;
    exponent += zeros;

    int power = exponent < 0 ? -exponent : exponent;
    size_t room = (size_t)(exponent < 0 ? (long)power * 7 / 10 : (long)power * 31 / 100) / 9 + 5;
    uint32_t limbs[room];
    size_t count = 0;
    for (uint64_t rest = mantissa; rest; rest /= BILLION)
        limbs[count++] = (uint32_t)(rest % BILLION);
    uint32_t step = exponent < 0 ? 244140625u : 1u << 29;
    int step_power = exponent < 0 ? 12 : 29;
    for (; power >= step_power; power -= step_power)
        count = multiply_small(limbs, count, step);
    if (power) {
        uint32_t factor = 1;
        while (power--)
            factor *= exponent < 0 ? 5 : 2;
        count = multiply_small(limbs, count, factor);
    }

    char *digits = out->digits;
    int length = 0;
    for (size_t i = count; i-- > 0;) {
        uint32_t limb = limbs[i], divisor = BILLION / 10;
        for (; divisor; divisor /= 10) {
            char digit = (char)('0' + limb / divisor % 10);
            if (length || digit != '0')
                digits[length++] = digit;
        }
    }
    out->point = length - (exponent < 0 ? -exponent : 0);
    while (length && digits[length - 1] == '0')
        length--;
    out->count = length;
}

void pc_fp_round(struct pc_decimal *decimal, long keep)
{
    if (keep >= decimal->count)
        return;
    if (keep < 0) {
        decimal->count = 0;
        return;
    }
    char *digits = decimal->digits;
    bool up = digits[keep] > '5' || (digits[keep] == '5' && (decimal->count > keep + 1 ||
                                                             (keep > 0 && (digits[keep - 1] & 1))));
    int count = (int)keep;
    if (up) {
        while (count && digits[count - 1] == '9')
            count--;
        if (count) {
            digits[count - 1]++;
        } else {
            digits[count++] = '1';
            decimal->point++;
        }
    }
    while (count && digits[count - 1] == '0')
        count--;
    decimal->count = count;
}

/* ---- десятичное в двоичное ---- */

struct format {
    int bits;
    int min_exponent;
    int max_exponent;
};

static const struct format formats[] = {
    [PC_FP_FLOAT] = {24, -149, 128},
    [PC_FP_DOUBLE] = {53, -1074, 1024},
    [PC_FP_LONG] = {64, -16445, 16384},
};

static long double scale(uint64_t mantissa, int exponent)
{
    union extended bits = {.value = 0};
    if (!mantissa)
        return 0;
    int shift = __builtin_clzll(mantissa);
    int biased = exponent - shift + 63 + 16383;
    if (biased >= 1) {
        bits.part.mantissa = mantissa << shift;
        bits.part.sign_exponent = (uint16_t)biased;
    } else {
        bits.part.mantissa = mantissa << (exponent + 16445);
    }
    return bits.value;
}

/* mantissa * 2^exponent (+ чуть-чуть, если sticky) с округлением под формат. */
static long double assemble(unsigned __int128 mantissa, long exponent, bool sticky, const struct format *format)
{
    if (!mantissa)
        return 0;
    uint64_t high = (uint64_t)(mantissa >> 64);
    int length = high ? 128 - __builtin_clzll(high) : 64 - __builtin_clzll((uint64_t)mantissa);
    long drop = length - format->bits;
    if (exponent + drop < format->min_exponent)
        drop = format->min_exponent - exponent;
    bool inexact = sticky;
    if (drop > length + 1) {
        errno = ERANGE;
        return 0;
    }
    if (drop > 0) {
        unsigned __int128 one = 1, half = one << (drop - 1);
        unsigned __int128 rest = mantissa & ((half << 1) - 1);
        mantissa = drop < 128 ? mantissa >> drop : 0;
        exponent += drop;
        inexact |= rest != 0;
        if (rest > half || (rest == half && (sticky || (mantissa & 1))))
            mantissa++;
        if (mantissa >> format->bits) {
            mantissa >>= 1;
            exponent++;
        }
    }
    if (inexact && (!mantissa || !(mantissa >> (format->bits - 1))))
        errno = ERANGE;
    if (!mantissa)
        return 0;
    uint64_t result = (uint64_t)mantissa;
    if (exponent + 64 - __builtin_clzll(result) > format->max_exponent) {
        errno = ERANGE;
        return __builtin_infl();
    }
    return scale(result, (int)exponent);
}

struct big {
    uint32_t *limbs;
    size_t count;
};

static void big_multiply_add(struct big *big, uint32_t factor, uint32_t add)
{
    uint64_t carry = add;
    for (size_t i = 0; i < big->count; i++) {
        carry += (uint64_t)big->limbs[i] * factor;
        big->limbs[i] = (uint32_t)carry;
        carry >>= 32;
    }
    if (carry)
        big->limbs[big->count++] = (uint32_t)carry;
}

static void big_power_ten(struct big *big, long power)
{
    for (; power >= 9; power -= 9)
        big_multiply_add(big, BILLION, 0);
    uint32_t factor = 1;
    while (power-- > 0)
        factor *= 10;
    big_multiply_add(big, factor, 0);
}

static long big_length(const struct big *big)
{
    return big->count ? (long)big->count * 32 - __builtin_clz(big->limbs[big->count - 1]) : 0;
}

static void big_shift_left(struct big *big, long shift)
{
    size_t words = (size_t)shift / 32;
    unsigned bits = (unsigned)shift % 32;
    if (!big->count)
        return;
    big->limbs[big->count] = 0;
    for (size_t i = big->count + 1; i-- > 0;) {
        uint32_t low = i && bits ? big->limbs[i - 1] >> (32 - bits) : 0;
        big->limbs[i + words] = (big->limbs[i] << bits) | low;
    }
    memset(big->limbs, 0, words * sizeof(*big->limbs));
    big->count += words + 1;
    while (big->count && !big->limbs[big->count - 1])
        big->count--;
}

static int big_compare(const struct big *a, const struct big *b)
{
    if (a->count != b->count)
        return a->count < b->count ? -1 : 1;
    for (size_t i = a->count; i-- > 0;)
        if (a->limbs[i] != b->limbs[i])
            return a->limbs[i] < b->limbs[i] ? -1 : 1;
    return 0;
}

static void big_subtract(struct big *a, const struct big *b)
{
    int64_t borrow = 0;
    for (size_t i = 0; i < a->count; i++) {
        int64_t value = (int64_t)a->limbs[i] - (i < b->count ? b->limbs[i] : 0) + borrow;
        a->limbs[i] = (uint32_t)value;
        borrow = value >> 32;
    }
    while (a->count && !a->limbs[a->count - 1])
        a->count--;
}

static long double from_decimal(const char *text, const char *stop, long count, long exponent, bool sticky,
                                const struct format *format)
{
    long width = count + (exponent < 0 ? -exponent : exponent);
    size_t room = (size_t)width / 9 * 2 + 24;
    uint32_t stack[256], *heap = NULL, *memory = stack;
    if (room * 2 > sizeof(stack) / sizeof(stack[0])) {
        heap = malloc(room * 2 * sizeof(*heap));
        if (!heap)
            return 0;
        memory = heap;
    }
    struct big top = {memory, 0}, bottom = {memory + room, 0};
    uint32_t chunk = 0, factor = 1;
    for (; count && text < stop; text++) {
        if (*text < '0' || *text > '9')
            continue;
        chunk = chunk * 10 + (uint32_t)(*text - '0');
        factor *= 10;
        count--;
        if (factor == BILLION || !count) {
            big_multiply_add(&top, factor, chunk);
            chunk = 0;
            factor = 1;
        }
    }
    if (exponent > 0)
        big_power_ten(&top, exponent);
    bottom.limbs[bottom.count++] = 1;
    if (exponent < 0)
        big_power_ten(&bottom, -exponent);

    long shift = big_length(&bottom) - big_length(&top);
    if (shift > 0)
        big_shift_left(&top, shift);
    else if (shift < 0)
        big_shift_left(&bottom, -shift);
    unsigned __int128 quotient = 0;
    for (int i = 0; i < 68; i++) {
        quotient <<= 1;
        if (big_compare(&top, &bottom) >= 0) {
            big_subtract(&top, &bottom);
            quotient |= 1;
        }
        big_shift_left(&top, 1);
    }
    sticky |= top.count != 0;
    free(heap);
    return assemble(quotient, -shift - 67, sticky, format);
}

static bool digit_value(char c, int base, int *value)
{
    if (c >= '0' && c <= '9')
        *value = c - '0';
    else if (base == 16 && (c | 32) >= 'a' && (c | 32) <= 'f')
        *value = (c | 32) - 'a' + 10;
    else
        return false;
    return true;
}

static const char *parse_exponent(const char *text, char mark, long *exponent)
{
    if ((*text | 32) != mark)
        return text;
    const char *p = text + 1;
    bool negative = *p == '-';
    if (*p == '+' || *p == '-')
        p++;
    if (*p < '0' || *p > '9')
        return text;
    long value = 0;
    for (; *p >= '0' && *p <= '9'; p++)
        if (value < 100000000)
            value = value * 10 + (*p - '0');
    *exponent += negative ? -value : value;
    return p;
}

static bool word(const char *text, const char *lower)
{
    while (*lower)
        if ((*text++ | 32) != *lower++)
            return false;
    return true;
}

static long double parse_hex(const char *text, const char **end, const struct format *format)
{
    unsigned __int128 mantissa = 0;
    long exponent = 0;
    bool any = false, point = false, sticky = false;
    const char *p = text;
    int digit;
    for (;; p++) {
        if (*p == '.' && !point) {
            point = true;
            continue;
        }
        if (!digit_value(*p, 16, &digit))
            break;
        any = true;
        if (mantissa >> 120) {
            sticky |= digit != 0;
            exponent += point ? 0 : 4;
        } else {
            mantissa = mantissa << 4 | (unsigned)digit;
            exponent -= point ? 4 : 0;
        }
    }
    if (!any) {
        *end = text - 1;
        return 0;
    }
    *end = parse_exponent(p, 'p', &exponent);
    return assemble(mantissa, exponent, sticky, format);
}

static long double parse_decimal(const char *text, const char **end, enum pc_fp_kind kind)
{
    static const double powers[] = {1e0,  1e1,  1e2,  1e3,  1e4,  1e5,  1e6,  1e7,  1e8,  1e9,  1e10, 1e11,
                                    1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22};
    const long limit = kind == PC_FP_LONG ? PC_FP_DIGITS_LONG : PC_FP_DIGITS_DOUBLE;
    const char *p = text, *first = NULL;
    long count = 0, significant = 0, after_point = 0, significant_after = 0, exponent = 0;
    uint64_t small = 0;
    bool any = false, point = false, sticky = false;
    for (;; p++) {
        if (*p == '.' && !point) {
            point = true;
            continue;
        }
        if (*p < '0' || *p > '9')
            break;
        any = true;
        after_point += point;
        if (!first && *p == '0')
            continue;
        if (!first)
            first = p;
        count++;
        if (count > limit) {
            sticky |= *p != '0';
            continue;
        }
        if (count <= 19)
            small = small * 10 + (uint64_t)(*p - '0');
        if (*p != '0') {
            significant = count;
            significant_after = after_point;
        }
    }
    if (!any) {
        *end = text;
        return 0;
    }
    const char *stop = p;
    *end = parse_exponent(p, 'e', &exponent);
    if (!first)
        return 0;
    if (sticky) {
        significant = limit;
        significant_after = after_point - (count - limit);
    }
    for (long extra = count < 19 ? count - significant : 19 - significant; extra > 0; extra--)
        small /= 10;
    long scale_ten = exponent - significant_after;
    const char *scan = first;
    long before = 0;
    for (long seen = 0; scan < stop && *scan != '.'; scan++)
        before += ++seen > significant;
    if (!significant_after)
        scale_ten += before;
    if (kind != PC_FP_LONG && !sticky && significant <= 19 && small <= (1ULL << 53) && scale_ten >= -22 &&
        scale_ten <= 22 && kind == PC_FP_DOUBLE) {
        double value = (double)small;
        return scale_ten < 0 ? value / powers[-scale_ten] : value * powers[scale_ten];
    }
    if (scale_ten + significant > 5000 || scale_ten + significant < -5000) {
        errno = ERANGE;
        return scale_ten > 0 || scale_ten + significant > 0 ? __builtin_infl() : 0;
    }
    return from_decimal(first, stop, significant, scale_ten, sticky, &formats[kind]);
}

long double pc_fp_parse(const char *text, const char **end, enum pc_fp_kind kind)
{
    const char *p = text;
    bool negative = *p == '-';
    if (*p == '+' || *p == '-')
        p++;
    long double value;
    const char *stop = p;
    if (word(p, "inf")) {
        stop = p + (word(p, "infinity") ? 8 : 3);
        value = __builtin_infl();
    } else if (word(p, "nan")) {
        stop = p + 3;
        if (*stop == '(') {
            const char *q = stop + 1;
            while ((*q >= '0' && *q <= '9') || ((*q | 32) >= 'a' && (*q | 32) <= 'z') || *q == '_')
                q++;
            if (*q == ')')
                stop = q + 1;
        }
        value = __builtin_nanl("");
    } else if (p[0] == '0' && (p[1] | 32) == 'x') {
        value = parse_hex(p + 2, &stop, &formats[kind]);
    } else {
        value = parse_decimal(p, &stop, kind);
    }
    *end = stop == p ? text : stop;
    return negative ? -value : value;
}
