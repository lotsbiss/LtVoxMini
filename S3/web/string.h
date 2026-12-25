#pragma once

/* Freestanding libc entry points supplied by the offline player. */
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

void *memcpy(void *destination, const void *source, size_t bytes);
void *memset(void *destination, int value, size_t bytes);
int memcmp(const void *left, const void *right, size_t bytes);
size_t strlen(const char *text);
int strcmp(const char *left, const char *right);
char *strchr(const char *text, int character);

#ifdef __cplusplus
}
#endif
