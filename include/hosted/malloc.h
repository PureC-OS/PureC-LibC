#pragma once
#include "stdlib.h"

#ifdef __cplusplus
extern "C" {
#endif

void *memalign(size_t alignment, size_t size);
size_t malloc_usable_size(void *pointer);

#ifdef __cplusplus
}
#endif
