/*
 * Wake-on-LAN: the signal that turns a sleeping PC on (wake_on_lan.h). First
 * written by AorsiniYT for vita-moonlight; sent again every second since 2.0.
 */

#include "wake_on_lan.h"
#include "wake_logic.h"
#include "log.h"

#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#include <psp2/kernel/threadmgr.h>

#define WOL_PORT 9

/* What the repeating thread sends. Written before it starts, by the menus. */
static uint8_t wol_packet[WOL_PACKET_SIZE];
static char wol_address[32];

/* Each start has its number: a thread whose number is no longer the current one
 * ends, so a second press or wake_pc_stop() never leaves two of them. */
static volatile int wol_run = 0;

static bool send_to(int sock, const char *address, const uint8_t *packet) {
  struct sockaddr_in to = {0};
  to.sin_family = AF_INET;
  to.sin_port = htons(WOL_PORT);
  to.sin_addr.s_addr = inet_addr(address);
  return sendto(sock, packet, WOL_PACKET_SIZE, 0, (struct sockaddr *)&to, sizeof(to)) == WOL_PACKET_SIZE;
}

/* To the PC's network, and to every machine of the Vita's own: when the PC's
 * address has changed since, the second still reaches it. */
static bool send_signal(const char *address, const uint8_t *packet) {
  int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (sock < 0)
    return false;
  int broadcast = 1;
  setsockopt(sock, SOL_SOCKET, SO_BROADCAST, &broadcast, sizeof(broadcast));
  bool sent = send_to(sock, address, packet);
  sent = send_to(sock, "255.255.255.255", packet) || sent;
  close(sock);
  return sent;
}

static int repeat_thread(SceSize args, void *argp) {
  int run = *(int *)argp;
  uint8_t packet[WOL_PACKET_SIZE];
  char address[sizeof(wol_address)];
  memcpy(packet, wol_packet, sizeof(packet));
  memcpy(address, wol_address, sizeof(address));
  int sent = 0;
  for (int i = 1; i < WOL_REPEAT_S; i++) {
    sceKernelDelayThread(1000 * 1000);
    if (run != wol_run)
      break;
    if (send_signal(address, packet))
      sent++;
  }
  LOGI("wake", "signal sent %d more times", sent);
  return sceKernelExitDeleteThread(0);
}

bool wake_pc_start(const char *mac, const char *ip) {
  uint8_t bytes[6];
  if (!wol_parse_mac(mac, bytes) || !wol_broadcast_address(ip, wol_address, sizeof(wol_address))) {
    LOGW("wake", "no signal sent: network address or IP address not usable");
    return false;
  }
  wol_build_packet(bytes, wol_packet);
  int run = ++wol_run;
  bool sent = send_signal(wol_address, wol_packet);
  LOGI("wake", "signal to %s: %s", wol_address, sent ? "sent" : "refused");
  SceUID thread = sceKernelCreateThread("WakePC", repeat_thread, 0x10000100, 0x4000, 0, 0, NULL);
  if (thread >= 0 && sceKernelStartThread(thread, sizeof(run), &run) < 0)
    sceKernelDeleteThread(thread);
  return sent;
}

void wake_pc_stop(void) {
  wol_run++;
}
