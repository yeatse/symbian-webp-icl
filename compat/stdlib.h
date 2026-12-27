#ifndef WEBP_COMPAT_STDLIB_H
#define WEBP_COMPAT_STDLIB_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
void* malloc(size_t size);
void* calloc(size_t count, size_t size);
void free(void* ptr);
#define abs(x) __builtin_abs(x)
#ifdef __cplusplus
}
#endif
#endif
