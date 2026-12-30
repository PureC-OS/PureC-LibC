#pragma once

#include <stdbool.h>
#include <stddef.h>

/* Размер буфера digits для pc_fp_digits: точных цифр у long double не бывает больше. */
#define PC_FP_DIGITS_DOUBLE 800
#define PC_FP_DIGITS_LONG 11600

/* Значение = 0.d1d2d3... * 10^point, цифры точные, хвостовые нули срезаны. У нуля count = 0. */
struct pc_decimal {
    char *digits;
    int count;
    int point;
};

/* value должно быть конечным и неотрицательным. */
void pc_fp_digits(long double value, struct pc_decimal *out);
/* Оставить keep значащих цифр, половина округляется к чётной. */
void pc_fp_round(struct pc_decimal *decimal, long keep);

enum pc_fp_kind { PC_FP_FLOAT, PC_FP_DOUBLE, PC_FP_LONG };

/* Число без пробелов впереди. *end = text, если числа нет. Ставит errno = ERANGE. */
long double pc_fp_parse(const char *text, const char **end, enum pc_fp_kind kind);
