#ifndef WAKE_LOGIC_H
#define WAKE_LOGIC_H

/* Wake-on-LAN, the parts without a Vita call: reading a network address,
 * building the packet, the broadcast address of the PC's network. Tested on a
 * PC (tools/tests/test_misc.c). */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define WOL_PACKET_SIZE 102

/* One signal can be lost, and some network cards miss the first: it is sent
 * once a second for this long (as chiaki-ng does for a console), or until a
 * stream starts. */
#define WOL_REPEAT_S 30

/* "AA:BB:CC:DD:EE:FF" to six bytes. False when it is not a network address. */
static inline bool wol_parse_mac(const char *mac, uint8_t out[6]) {
  unsigned int m[6];
  char extra;
  if (mac == NULL || sscanf(mac, "%2x:%2x:%2x:%2x:%2x:%2x%c", &m[0], &m[1], &m[2], &m[3], &m[4], &m[5], &extra) != 6)
    return false;
  unsigned int any = 0;
  for (int i = 0; i < 6; i++) {
    out[i] = (uint8_t)m[i];
    any |= m[i];
  }
  return any != 0;   /* 00:00:00:00:00:00 is what Sunshine gives when it does not know */
}

/* Six 0xFF, then the address sixteen times. */
static inline void wol_build_packet(const uint8_t mac[6], uint8_t out[WOL_PACKET_SIZE]) {
  memset(out, 0xFF, 6);
  for (int i = 0; i < 16; i++)
    memcpy(out + 6 + i * 6, mac, 6);
}

/* The PC's address with its last number replaced by 255. False when ip is not
 * an IPv4 address. */
static inline bool wol_broadcast_address(const char *ip, char *out, size_t n) {
  unsigned int a, b, c, d;
  char extra;
  if (ip == NULL || sscanf(ip, "%3u.%3u.%3u.%3u%c", &a, &b, &c, &d, &extra) != 4 || a > 255 || b > 255 || c > 255 || d > 255)
    return false;
  return snprintf(out, n, "%u.%u.%u.255", a, b, c) < (int)n;
}

#endif
