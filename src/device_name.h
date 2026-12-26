#ifndef DEVICE_NAME_H
#define DEVICE_NAME_H

/* A PC's name is also the name of its folder in the data folder (its pairing
 * keys and settings): it must be a plain folder name. Kept free of Vita calls:
 * tested on a PC (tools/tests/test_misc.c). */

#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <strings.h>
#include "text.h"

#define DEVICE_NAME_FORBIDDEN "/\\:*?\"<>|"

static inline bool device_name_valid(const char *name) {
  return name && name[0] && strcmp(name, ".") != 0 && strcmp(name, "..") != 0 &&
         !strpbrk(name, DEVICE_NAME_FORBIDDEN);
}

/* Makes a name announced on the network (mDNS) usable as a folder name: the
 * forbidden characters become '-', and a name left empty, "." or ".." becomes
 * `fallback`. */
static inline void device_name_sanitize(char *name, size_t size, const char *fallback) {
  if (!name || size == 0)
    return;
  for (char *p = name; *p; p++)
    if (strchr(DEVICE_NAME_FORBIDDEN, *p))
      *p = '-';
  if (!device_name_valid(name)) {
    text_copy(name, size, fallback);
  }
}

/* The length of a network name without the ".local" of mDNS. */
static inline size_t device_host_length(const char *host) {
  size_t n = strlen(host);
  return n > 6 && strcasecmp(host + n - 6, ".local") == 0 ? n - 6 : n;
}

/* Whether two network names are those of the same PC: "MINI-PC", as Sunshine
 * gives it, and "mini-pc.local", as it is announced. */
static inline bool device_same_host(const char *a, const char *b) {
  size_t n = device_host_length(a);
  return n > 0 && n == device_host_length(b) && strncasecmp(a, b, n) == 0;
}

/* A name given by a PC that can be kept: it goes into a file, one line each. */
static inline bool device_host_usable(const char *host) {
  size_t n = host ? strlen(host) : 0;
  if (n == 0 || n > 63)
    return false;
  for (const unsigned char *p = (const unsigned char *)host; *p; p++)
    if (*p <= ' ' || *p == 127)
      return false;
  return true;
}

#endif // DEVICE_NAME_H
