#include "route.h"

#include <stdio.h>
#include <string.h>

#include "check_host.h"

/* The four numbers of a dotted IPv4 address, or false. */
static bool parse_ipv4(const char *s, unsigned int out[4]) {
  if (s == NULL)
    return false;
  for (int part = 0; part < 4; part++) {
    unsigned int value = 0;
    int digits = 0;
    while (*s >= '0' && *s <= '9') {
      value = value * 10 + (unsigned int)(*s - '0');
      s++;
      if (++digits > 3)
        return false;
    }
    if (digits == 0 || value > 255)
      return false;
    out[part] = value;
    if (part < 3) {
      if (*s != '.')
        return false;
      s++;
    }
  }
  return *s == '\0';
}

bool route_is_ipv4(const char *s) {
  unsigned int n[4];
  return parse_ipv4(s, n);
}

bool route_is_private_ipv4(const char *s) {
  unsigned int n[4];
  if (!parse_ipv4(s, n))
    return false;
  return n[0] == 0 || n[0] == 10 || n[0] == 127 ||
         (n[0] == 100 && n[1] >= 64 && n[1] <= 127) ||
         (n[0] == 169 && n[1] == 254) ||
         (n[0] == 172 && n[1] >= 16 && n[1] <= 31) ||
         (n[0] == 192 && n[1] == 168);
}

bool route_same_network(const char *a, const char *b, const char *mask) {
  unsigned int x[4], y[4], m[4];
  if (!parse_ipv4(a, x) || !parse_ipv4(b, y) || !parse_ipv4(mask, m))
    return true;
  for (int i = 0; i < 4; i++)
    if ((x[i] & m[i]) != (y[i] & m[i]))
      return false;
  return true;
}

bool route_internet_address_usable(const char *external) {
  return external != NULL && external[0] != '\0' && !route_is_private_ipv4(external);
}

bool route_internet_address_refreshable(const char *external) {
  return external == NULL || external[0] == '\0' || route_is_ipv4(external);
}

const char *route_address(const device_info_t *info, bool away) {
  return away ? info->external : info->internal;
}

void route_clean_address(const char *in, char *out, size_t n) {
  if (n == 0)
    return;
  out[0] = '\0';
  if (in == NULL)
    return;
  while (*in == ' ' || *in == '\t')
    in++;
  size_t len = strlen(in);
  /* a port written after it: "a.b.c.d:47989", "name : 47989" */
  size_t end = len;
  while (end > 0 && (in[end - 1] == ' ' || in[end - 1] == '\t'))
    end--;
  size_t digits = end;
  while (digits > 0 && in[digits - 1] >= '0' && in[digits - 1] <= '9')
    digits--;
  size_t colon = digits;
  while (colon > 0 && (in[colon - 1] == ' ' || in[colon - 1] == '\t'))
    colon--;
  if (digits < end && colon > 0 && in[colon - 1] == ':')
    end = colon - 1;
  while (end > 0 && (in[end - 1] == ' ' || in[end - 1] == '\t'))
    end--;
  snprintf(out, n, "%.*s", (int)end, in);
}

int route_typed_port(const char *in) {
  if (!in)
    return 0;
  char address[256];
  route_clean_address(in, address, sizeof(address));
  const char *start = strstr(in, address);
  const char *colon = start && address[0] ? strchr(start + strlen(address), ':') : NULL;
  int port = 0;
  if (!colon || sscanf(colon + 1, "%5d", &port) != 1 || port < 1 || port > 65535)
    return 0;
  return port;
}

void route_set_home_address(device_info_t *info, const char *address) {
  route_clean_address(address, info->internal, sizeof(info->internal));
}

void route_set_internet_address(device_info_t *info, const char *address) {
  route_clean_address(address, info->external, sizeof(info->external));
}

bool route_apply_public_ip(device_info_t *info, const char *public_ip) {
  if (!route_is_ipv4(public_ip) || route_is_private_ipv4(public_ip))
    return false;
  if (!route_internet_address_refreshable(info->external) || strcmp(info->external, public_ip) == 0)
    return false;
  route_set_internet_address(info, public_ip);
  return true;
}

int route_host_state(bool away, const device_info_t *info, int scan_status, const char *current_ip, bool on_lan,
                     bool via_internet, bool pending_update) {
  if (away) {
    /* Heard on this network: the Vita is at home, whatever the Internet
     * address answers (the box may send it back inside). */
    if (on_lan)
      return HOST_STATE_AT_HOME;
    if (!route_internet_address_usable(info->external))
      return HOST_STATE_NO_ADDRESS;
    return scan_status == HOST_ONLINE ? HOST_STATE_ONLINE : HOST_STATE_OFFLINE;
  }
  if (pending_update)
    return HOST_STATE_MOVED;
  if (current_ip && current_ip[0] && strcmp(info->internal, current_ip) != 0)
    return HOST_STATE_MOVED;
  if (scan_status == HOST_ONLINE)
    return HOST_STATE_ONLINE;
  /* Silent at home, answering over the Internet: the Vita is away. */
  return via_internet ? HOST_STATE_AWAY_ONLY : HOST_STATE_OFFLINE;
}

const char *route_address_for_log(const char *address, char *out, size_t n) {
  if (n == 0)
    return out;
  out[0] = '\0';
  if (address == NULL || address[0] == '\0')
    return out;
  if (route_is_ipv4(address)) {
    if (route_is_private_ipv4(address)) {
      snprintf(out, n, "%s", address);
    } else {
      unsigned a = 0, b = 0;
      sscanf(address, "%u.%u", &a, &b);
      snprintf(out, n, "%u.%u.x.x", a, b);
    }
    return out;
  }
  // A name: its last two labels, the rest hidden.
  const char *last = strrchr(address, '.');
  const char *cut = NULL;
  if (last != NULL && last != address) {
    for (const char *p = last - 1; p > address; p--) {
      if (*p == '.') {
        cut = p;
        break;
      }
    }
  }
  if (cut != NULL)
    snprintf(out, n, "x%s", cut);
  else
    snprintf(out, n, "x");
  return out;
}
