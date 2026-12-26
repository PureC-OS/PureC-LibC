#ifndef PUREC_HOSTED_UCHAR_H
#define PUREC_HOSTED_UCHAR_H

#include <stddef.h>
#include "wchar.h"

#define __STDC_UTF_16__ 1
#define __STDC_UTF_32__ 1

#ifdef __cplusplus
extern "C" {
#else
typedef __CHAR16_TYPE__ char16_t;
typedef __CHAR32_TYPE__ char32_t;
#endif

size_t mbrtoc16(char16_t *out, const char *text, size_t count, mbstate_t *state);
size_t c16rtomb(char *out, char16_t unit, mbstate_t *state);
size_t mbrtoc32(char32_t *out, const char *text, size_t count, mbstate_t *state);
size_t c32rtomb(char *out, char32_t code, mbstate_t *state);

#ifdef __cplusplus
}
#endif
#endif
