#ifndef PC_LIBM_LOG_DATA_H
#define PC_LIBM_LOG_DATA_H

#include "internal.h"

#define PCM_LOG_BITS 7
#define PCM_LOG_N (1 << PCM_LOG_BITS)
#define PCM_LOG_OFF 0x3fe6b00000000000ull

// tab[j]: invc ~ 1/центр корзины, logc_hi + logc_lo = -log(invc) точно
PCM_HIDDEN extern const struct pcm_log_data {
    double ln2hi, ln2lo;
    double invln2hi, invln2lo;
    double invln10hi, invln10lo;
    struct { double invc, logc_hi, logc_lo; } tab[PCM_LOG_N];
} pcm_log_data;

#endif
