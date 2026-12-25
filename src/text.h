#ifndef TEXT_H
#define TEXT_H

/* Copying text into a fixed buffer. */

#include <stddef.h>
#include <string.h>

/* Copies src, cut to fit, always ended. Returns dst. */
static inline char *text_copy(char *dst, size_t size, const char *src) {
  if (size > 0) {
    size_t length = src != NULL ? strnlen(src, size - 1) : 0;
    memcpy(dst, src != NULL ? src : "", length);
    dst[length] = 0;
  }
  return dst;
}

/* For an array, whose size the compiler knows. */
#define TEXT_SET(array, src) text_copy((array), sizeof(array), (src))

#endif
