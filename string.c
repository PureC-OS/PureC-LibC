// PureC hosted libc: ANSI string + memory primitives.
// Self-contained, no syscalls; used by every ported program (TCC first).

#include "include/hosted/string.h"
#include "include/hosted/errno.h"
#include <stdbool.h>
#include <stdint.h>

typedef long long vec __attribute__((vector_size(16), aligned(1), may_alias));
typedef uint64_t word8 __attribute__((aligned(1), may_alias));
typedef uint32_t word4 __attribute__((aligned(1), may_alias));
typedef uint16_t word2 __attribute__((aligned(1), may_alias));

#define REP_MIN 2048
#define LOAD(p, off) (*(const vec *)((p) + (off)))
#define STORE(p, off, v) (*(vec *)((p) + (off)) = (v))
#define KEEP_LOOPS __attribute__((optimize("no-tree-loop-distribute-patterns")))

/* До 64 байт: сначала всё прочитать, потом записать, поэтому годится и для memmove. */
static inline void copy_small(uint8_t *d, const uint8_t *s, size_t n) {
    if (n >= 32) {
        vec a = LOAD(s, 0), b = LOAD(s, 16), c = LOAD(s, n - 32), e = LOAD(s, n - 16);
        STORE(d, 0, a);
        STORE(d, 16, b);
        STORE(d, n - 32, c);
        STORE(d, n - 16, e);
    } else if (n >= 16) {
        vec a = LOAD(s, 0), b = LOAD(s, n - 16);
        STORE(d, 0, a);
        STORE(d, n - 16, b);
    } else if (n >= 8) {
        uint64_t a = *(const word8 *)s, b = *(const word8 *)(s + n - 8);
        *(word8 *)d = a;
        *(word8 *)(d + n - 8) = b;
    } else if (n >= 4) {
        uint32_t a = *(const word4 *)s, b = *(const word4 *)(s + n - 4);
        *(word4 *)d = a;
        *(word4 *)(d + n - 4) = b;
    } else if (n >= 2) {
        uint16_t a = *(const word2 *)s, b = *(const word2 *)(s + n - 2);
        *(word2 *)d = a;
        *(word2 *)(d + n - 2) = b;
    } else if (n) {
        *d = *s;
    }
}

KEEP_LOOPS static void copy_forward(uint8_t *d, const uint8_t *s, size_t n) {
    vec tail0 = LOAD(s, n - 64), tail1 = LOAD(s, n - 48), tail2 = LOAD(s, n - 32), tail3 = LOAD(s, n - 16);
    uint8_t *end = d + n;
    while (n > 64) {
        vec a = LOAD(s, 0), b = LOAD(s, 16), c = LOAD(s, 32), e = LOAD(s, 48);
        STORE(d, 0, a);
        STORE(d, 16, b);
        STORE(d, 32, c);
        STORE(d, 48, e);
        d += 64;
        s += 64;
        n -= 64;
    }
    STORE(end, -64, tail0);
    STORE(end, -48, tail1);
    STORE(end, -32, tail2);
    STORE(end, -16, tail3);
}

KEEP_LOOPS static void copy_backward(uint8_t *d, const uint8_t *s, size_t n) {
    vec head0 = LOAD(s, 0), head1 = LOAD(s, 16), head2 = LOAD(s, 32), head3 = LOAD(s, 48);
    while (n > 64) {
        vec a = LOAD(s, n - 16), b = LOAD(s, n - 32), c = LOAD(s, n - 48), e = LOAD(s, n - 64);
        STORE(d, n - 16, a);
        STORE(d, n - 32, b);
        STORE(d, n - 48, c);
        STORE(d, n - 64, e);
        n -= 64;
    }
    STORE(d, 0, head0);
    STORE(d, 16, head1);
    STORE(d, 32, head2);
    STORE(d, 48, head3);
}

void *memcpy(void *destination, const void *source, size_t count) {
    if (count <= 64) {
        copy_small(destination, source, count);
        return destination;
    }
#ifdef __x86_64__
    if (count >= REP_MIN) {
        void *d = destination;
        __asm__ volatile("rep movsb" : "+D"(d), "+S"(source), "+c"(count) : : "memory");
        return destination;
    }
#endif
    copy_forward(destination, source, count);
    return destination;
}

void *memmove(void *destination, const void *source, size_t count) {
    uintptr_t ahead = (uintptr_t)destination - (uintptr_t)source;
    if (count <= 64)
        copy_small(destination, source, count);
    else if (ahead >= count && -ahead >= count)
        memcpy(destination, source, count);
    else if (ahead >= count)
        copy_forward(destination, source, count);
    else if (ahead)
        copy_backward(destination, source, count);
    return destination;
}

KEEP_LOOPS void *memset(void *destination, int value, size_t count) {
    uint8_t *d = (uint8_t *)destination;
    uint64_t pattern = (uint8_t)value * 0x0101010101010101ULL;
    if (count < 16) {
        if (count >= 8) {
            *(word8 *)d = pattern;
            *(word8 *)(d + count - 8) = pattern;
        } else if (count >= 4) {
            *(word4 *)d = (uint32_t)pattern;
            *(word4 *)(d + count - 4) = (uint32_t)pattern;
        } else {
            for (size_t i = 0; i < count; i++) d[i] = (uint8_t)value;
        }
        return destination;
    }
#ifdef __x86_64__
    if (count >= REP_MIN) {
        __asm__ volatile("rep stosb" : "+D"(d), "+c"(count) : "a"(value) : "memory");
        return destination;
    }
#endif
    vec wide = {(long long)pattern, (long long)pattern};
    for (size_t i = 0; i + 16 <= count; i += 16) STORE(d, i, wide);
    STORE(d, count - 16, wide);
    return destination;
}

int memcmp(const void *left, const void *right, size_t count) {
    const uint8_t *l = (const uint8_t *)left;
    const uint8_t *r = (const uint8_t *)right;
    size_t i = 0;
    while (i + 8 <= count && *(const word8 *)(l + i) == *(const word8 *)(r + i)) i += 8;
    for (; i < count; i++) {
        if (l[i] != r[i]) return l[i] < r[i] ? -1 : 1;
    }
    return 0;
}

#define ONES 0x0101010101010101ULL
#define HIGHS 0x8080808080808080ULL
#define HAS_ZERO(x) (((x) - ONES) & ~(x) & HIGHS)

void *memchr(const void *buffer, int value, size_t count) {
    const uint8_t *b = (const uint8_t *)buffer;
    uint64_t pattern = (uint8_t)value * ONES;
    size_t i = 0;
    while (i + 8 <= count && !HAS_ZERO(*(const word8 *)(b + i) ^ pattern)) i += 8;
    for (; i < count; i++) {
        if (b[i] == (uint8_t)value) return (void *)(b + i);
    }
    return 0;
}

size_t strlen(const char *text) {
    const char *p = text;
    for (; (uintptr_t)p & 7; p++) {
        if (!*p) return (size_t)(p - text);
    }
    /* Выровненное слово не пересекает границу страницы. */
    while (!HAS_ZERO(*(const word8 *)p)) p += 8;
    while (*p) p++;
    return (size_t)(p - text);
}

size_t strnlen(const char *text, size_t capacity) {
    size_t length = 0;
    while (length < capacity && text[length]) length++;
    return length;
}

int strcmp(const char *left, const char *right) {
    while (*left && *left == *right) { left++; right++; }
    return (unsigned char)*left - (unsigned char)*right;
}

int strcoll(const char *left, const char *right) {
    // C locale: collation == byte order.
    return strcmp(left, right);
}

int strncmp(const char *left, const char *right, size_t count) {
    for (size_t i = 0; i < count; i++) {
        unsigned char l = (unsigned char)left[i];
        unsigned char r = (unsigned char)right[i];
        if (l != r || !l) return l - r;
    }
    return 0;
}

char *strcpy(char *destination, const char *source) {
    char *d = destination;
    while ((*d++ = *source++)) ;
    return destination;
}

char *strncpy(char *destination, const char *source, size_t count) {
    size_t i = 0;
    for (; i < count && source[i]; i++) destination[i] = source[i];
    for (; i < count; i++) destination[i] = '\0';
    return destination;
}

char *strcat(char *destination, const char *source) {
    strcpy(destination + strlen(destination), source);
    return destination;
}

char *strncat(char *destination, const char *source, size_t count) {
    size_t base = strlen(destination);
    size_t i = 0;
    for (; i < count && source[i]; i++) destination[base + i] = source[i];
    destination[base + i] = '\0';
    return destination;
}

char *strchr(const char *text, int value) {
    for (; *text; text++) {
        if (*text == (char)value) return (char *)text;
    }
    return value == 0 ? (char *)text : 0;
}

char *strrchr(const char *text, int value) {
    const char *found = 0;
    for (; *text; text++) {
        if (*text == (char)value) found = text;
    }
    if (value == 0) return (char *)text;
    return (char *)found;
}

char *strstr(const char *haystack, const char *needle) {
    size_t nlen = strlen(needle);
    if (!nlen) return (char *)haystack;
    for (; *haystack; haystack++) {
        if (strncmp(haystack, needle, nlen) == 0) return (char *)haystack;
    }
    return 0;
}

size_t strspn(const char *text, const char *accept) {
    size_t count = 0;
    for (; text[count]; count++) {
        bool ok = false;
        for (const char *a = accept; *a; a++) {
            if (text[count] == *a) { ok = true; break; }
        }
        if (!ok) break;
    }
    return count;
}

size_t strcspn(const char *text, const char *reject) {
    size_t count = 0;
    for (; text[count]; count++) {
        for (const char *r = reject; *r; r++) {
            if (text[count] == *r) return count;
        }
    }
    return count;
}

char *strpbrk(const char *text, const char *accept) {
    for (; *text; text++) {
        for (const char *a = accept; *a; a++) {
            if (*text == *a) return (char *)text;
        }
    }
    return 0;
}

char *strtok_r(char *text, const char *delimiters, char **saved) {
    if (text) *saved = text;
    if (!*saved) return 0;
    *saved += strspn(*saved, delimiters);
    if (!**saved) { *saved = 0; return 0; }
    char *token = *saved;
    *saved += strcspn(*saved, delimiters);
    if (**saved) *(*saved)++ = '\0';
    else *saved = 0;
    return token;
}

char *strtok(char *text, const char *delimiters) {
    static char *saved;
    return strtok_r(text, delimiters, &saved);
}

// strdup/strndup need malloc;Allocated here to keep string.c
// syscall-free, the allocator lives in stdlib.c.
extern void *malloc(size_t size);

char *strdup(const char *text) {
    size_t length = strlen(text) + 1;
    char *copy = (char *)malloc(length);
    if (copy) memcpy(copy, text, length);
    return copy;
}

char *strndup(const char *text, size_t count) {
    size_t length = strnlen(text, count);
    char *copy = (char *)malloc(length + 1);
    if (!copy) return 0;
    memcpy(copy, text, length);
    copy[length] = '\0';
    return copy;
}

char *strerror(int code) {
    switch (code) {
        case 0: return "Success";
        case EPERM: return "Operation not permitted";
        case ENOENT: return "No such file or directory";
        case EINTR: return "Interrupted system call";
        case EIO: return "I/O error";
        case E2BIG: return "Argument list too long";
        case ENOEXEC: return "Exec format error";
        case EBADF: return "Bad file descriptor";
        case EAGAIN: return "Resource temporarily unavailable";
        case ENOMEM: return "Out of memory";
        case EACCES: return "Permission denied";
        case EFAULT: return "Bad address";
        case EBUSY: return "Device or resource busy";
        case EEXIST: return "File exists";
        case ENOTDIR: return "Not a directory";
        case EISDIR: return "Is a directory";
        case EINVAL: return "Invalid argument";
        case EMFILE: return "Too many open files";
        case ENOSPC: return "No space left on device";
        case ESPIPE: return "Illegal seek";
        case EROFS: return "Read-only file system";
        case EPROTO: return "Protocol error";
        case EPIPE: return "Broken pipe";
        case EMSGSIZE: return "Message too long";
        case EDOM: return "Math argument out of domain";
        case ERANGE: return "Math result not representable";
        case ENOSYS: return "Function not implemented";
        case ENOTEMPTY: return "Directory not empty";
        case ELOOP: return "Too many levels of symbolic links";
        default: return "Unknown error";
    }
}

static int ascii_lower(int c) { return (c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c; }

int strcasecmp(const char *left, const char *right) {
    for (;; left++, right++) {
        int a = ascii_lower((unsigned char)*left);
        int b = ascii_lower((unsigned char)*right);
        if (a != b) return a - b;
        if (!a) return 0;
    }
}

int strncasecmp(const char *left, const char *right, size_t count) {
    for (; count; count--, left++, right++) {
        int a = ascii_lower((unsigned char)*left);
        int b = ascii_lower((unsigned char)*right);
        if (a != b) return a - b;
        if (!a) return 0;
    }
    return 0;
}

int ffs(int value) { return value ? __builtin_ctz((unsigned)value) + 1 : 0; }

int ffsl(long value) { return value ? __builtin_ctzl((unsigned long)value) + 1 : 0; }

int ffsll(long long value) { return value ? __builtin_ctzll((unsigned long long)value) + 1 : 0; }
