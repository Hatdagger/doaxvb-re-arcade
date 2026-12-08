/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The few functions of <string.h> the arcade model needs, for the freestanding
   WebAssembly preview build; defined in preview.c. */
#ifndef ARCADE_UI_PREVIEW_STRING_H
#define ARCADE_UI_PREVIEW_STRING_H
#include <stddef.h>
void *memset(void *destination, int value, size_t size);
void *memcpy(void *destination, const void *source, size_t size);
void *memmove(void *destination, const void *source, size_t size);
int memcmp(const void *a, const void *b, size_t size);
char *strchr(const char *text, int c);
#endif
