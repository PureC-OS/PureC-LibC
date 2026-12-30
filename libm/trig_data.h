#ifndef PC_LIBM_TRIG_DATA_H
#define PC_LIBM_TRIG_DATA_H

#include "internal.h"

PCM_HIDDEN extern const struct pcm_trig_data {
    double invpio2;
    double pio2_1, pio2_2, pio2_3, pio2_3lo; // Коди-Уэйт
    double pio2_hi, pio2_lo;                 // Пэйн-Ханек
    uint64_t twoopi[24];                     // биты 2/pi, впереди 128 нулей
    double pi_hi, pi_lo;
    struct { double hi, lo; } atan_tab[65];  // atan(j/64)
} pcm_trig_data;

#endif
