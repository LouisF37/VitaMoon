/*
 * The report of a session given to a phone: which files, what is taken out of
 * them (src/report_logic.h), and the page itself, src/report.c as it is, asked
 * by real connections on this computer.
 * Every address and name here is made up (RFC 5737, RFC 7042).
 */
#include "test.h"
#include "report_logic.h"
#include "report.h"
#include "config.h"
#include "device.h"
#include "i18n.h"
#include "log.h"

#include <arpa/inet.h>
#include <dirent.h>
#include <netinet/in.h>
#include <psp2/io/dirent.h>
#include <pthread.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* ---------------- the Vita ---------------- */

CONFIGURATION config;
device_infos_t known_devices;
void devices_lock(void) {}
void devices_unlock(void) {}
int i18n_language(void) { return LANG_FR; }
char *tr(const char *english) { return (char *)english; }
void log_write(log_level level, const char *tag, const char *fmt, ...) {}
SceUInt64 sceKernelGetProcessTimeWide(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (SceUInt64)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}
int sceKernelGetRandomNumber(void *out, SceSize n) {
  for (SceSize i = 0; i < n; i++)
    ((unsigned char *)out)[i] = (unsigned char)(rand() >> 3);
  return 0;
}
static DIR *folder;
SceUID sceIoDopen(const char *path) {
  folder = opendir(path);
  return folder ? 1 : -1;
}
int sceIoDread(SceUID d, SceIoDirent *out) {
  struct dirent *e = readdir(folder);
  if (!e)
    return 0;
  snprintf(out->d_name, sizeof(out->d_name), "%s", e->d_name);
  return 1;
}
int sceIoDclose(SceUID d) { return closedir(folder); }

/* ---------------- what is taken out ---------------- */

static bool cleans(const char *in, const char *want) {
  report_private p;
  char out[2048];
  memset(&p, 0, sizeof(p));
  report_add_name(&p, "DESKTOP-SALON");
  report_add_name(&p, "maison.example.net");
  report_add_name(&p, "BUREAU-2.local");
  report_add_name(&p, "PC");   /* too short: would take words out */
  size_t n = report_clean(&p, in, strlen(in), out);
  out[n] = 0;
  if (strcmp(out, want) != 0)
    printf("    '%s'\n -> '%s'\n not '%s'\n", in, out, want);
  return strcmp(out, want) == 0 && n <= report_clean_room(strlen(in));
}

static void test_clean(void) {
  THAT(cleans("address 192.0.2.44, signal 86 %", "address [address 1], signal 86 %"));
  THAT(cleans("IP=192.0.2.44 then 198.51.100.7, 192.0.2.44:48010", "IP=[address 1] then [address 2], [address 1]:48010"));
  THAT(cleans("public address of the box: 203.0.x.x (STUN)", "public address of the box: [address 1] (STUN)"));
  THAT(cleans("rtspenc://192.0.2.44:48010</sessionUrl0>", "rtspenc://[address 1]:48010</sessionUrl0>"));
  THAT(cleans("mac 00:00:5E:00:53:0a, 00-00-5e-00-53-0b.", "mac [card 1], [card 2]."));
  THAT(cleans("v6 2001:db8::7 and fe80::1:2 and ::1", "v6 [address 1] and [address 2] and [address 3]"));
  THAT(cleans("Host desktop-salon.local ONLINE, DESKTOP-SALON, TV-CHAMBRE.local", "Host [PC 1] ONLINE, [PC 1], [device 1]"));
  THAT(cleans("BUREAU-2.local, bureau-2, info->name = BUREAU-2.local", "[PC 3], [PC 3], info->name = [PC 3]"));
  THAT(cleans("to maison.example.net:47989", "to [PC 2]:47989"));
  /* what is worth reading stays */
  const char *const same[] = {
    "19:20:29.779 I stream launching app 541164504: 960x544 at 60 fps, 8000 kbps (auto)",
    "date: 2026-12-25 19:20:29", "firmware 3.74, build main-328d425, VitaMoon v2.0.0-rc.1", "12.5 / 13.25 / 14.0 ms, 1.2.3.4.5",
    "PC sound, the PC started the app", "library (VitaIPTV's layout) -> 0x00000000", "ux0:data/vitamoon//stats/session-20261225-192040.txt",
    "a:b:c 1::2x", "", "0;1;2.5;-3;::"};
  for (int i = 0; i < (int)(sizeof(same) / sizeof(same[0])); i++)
    THAT(cleans(same[i], same[i]));
  /* cut anywhere, it reads nothing past the end (AddressSanitizer) */
  const char *text = "x 192.0.2.44 00:00:5E:00:53:0a desktop-salon.local 2001:db8::7";
  for (size_t n = 0; n <= strlen(text); n++) {
    report_private p;
    memset(&p, 0, sizeof(p));
    report_add_name(&p, "DESKTOP-SALON");
    char *in = malloc(n + 1), *out = malloc(report_clean_room(n));
    memcpy(in, text, n);
    char *exact = realloc(in, n ? n : 1);
    report_clean(&p, exact, n, out);
    free(exact);
    free(out);
  }
  THAT(true);
}

static session_entry session(const char *when, unsigned seconds) {
  session_entry s;
  memset(&s, 0, sizeof(s));
  snprintf(s.when, sizeof(s.when), "%s", when);
  s.id = 1;
  s.seconds = seconds;
  snprintf(s.pc, sizeof(s.pc), "DESKTOP-SALON");
  snprintf(s.name, sizeof(s.name), "Celeste <3");
  return s;
}

static void test_streams(void) {
  session_entry s = session("2026-12-25 19:46", 1200);
  THAT(report_has_stream(&s, "", "20261225-194610"));
  THAT(report_has_stream(&s, "", "20261225-200501"));    /* the connection dropped, and came back */
  THAT(!report_has_stream(&s, "", "20261225-194459"));
  THAT(!report_has_stream(&s, "", "20261225-203000"));
  THAT(!report_has_stream(&s, "2026-12-25 20:07", "20261225-200712"));   /* the next session's own */
  THAT(report_has_stream(&s, "2026-12-25 20:07", "20261225-200612"));
  THAT(!report_has_stream(&s, "", "2026"));
  s = session("2026-12-31 23:59", 600);
  THAT(report_has_stream(&s, "", "20270101-000501"));
}

static void test_request(void) {
  char name[64];
  bool head;
  THAT(report_read_request("GET /abc234/ HTTP/1.1\r\nHost: x\r\n", "abc234", name, sizeof(name), &head) == REPORT_ASK_MORE);
  THAT(report_read_request("GET /abc234 HTTP/1.1\r\n\r\n", "abc234", name, sizeof(name), &head) == REPORT_ASK_PAGE && !head);
  THAT(report_read_request("HEAD /abc234/ HTTP/1.1\r\n\r\n", "abc234", name, sizeof(name), &head) == REPORT_ASK_PAGE && head);
  THAT(report_read_request("GET /abc234/a.txt?x=1 HTTP/1.1\r\n\r\n", "abc234", name, sizeof(name), &head) == REPORT_ASK_FILE &&
       !strcmp(name, "a.txt"));
  THAT(report_read_request("GET / HTTP/1.1\r\n\r\n", "abc234", name, sizeof(name), &head) == REPORT_ASK_OTHER);
  THAT(report_read_request("GET /abc235/a.txt HTTP/1.1\r\n\r\n", "abc234", name, sizeof(name), &head) == REPORT_ASK_OTHER);
  THAT(report_read_request("GET /abc234xyz HTTP/1.1\r\n\r\n", "abc234", name, sizeof(name), &head) == REPORT_ASK_OTHER);
  THAT(report_read_request("POST /abc234 HTTP/1.1\r\n\r\n", "abc234", name, sizeof(name), &head) == REPORT_ASK_BAD);
  char big[300] = "GET /abc234/";
  memset(big + 12, 'a', 200);
  strcpy(big + 212, " HTTP/1.1\r\n\r\n");
  THAT(report_read_request(big, "abc234", name, sizeof(name), &head) == REPORT_ASK_OTHER);
}

/* ---------------- the page, by the network ---------------- */

static int port;
static char token[16];

static int dial(void) {
  int s = socket(AF_INET, SOCK_STREAM, 0);
  struct sockaddr_in at = {.sin_family = AF_INET, .sin_port = htons((uint16_t)port), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  struct timeval limit = {.tv_sec = 5};
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof(limit));
  return connect(s, (struct sockaddr *)&at, sizeof(at)) == 0 ? s : -1;
}

/* The whole answer to a request, freed by the caller; slow: read by small pieces. */
static char *ask(const char *method, const char *path, size_t *n, bool slow) {
  char request[300];
  int s = dial();
  snprintf(request, sizeof(request), "%s /%s%s HTTP/1.1\r\nHost: vita\r\n\r\n", method, token, path);
  /* in two pieces, as the network may cut it */
  send(s, request, 7, 0);
  usleep(20000);
  send(s, request + 7, strlen(request) - 7, 0);
  size_t room = 1 << 16, got = 0;
  char *all = malloc(room + 1);
  for (;;) {
    if (got == room)
      all = realloc(all, (room *= 2) + 1);
    size_t want = slow ? 9000 : room - got;
    ssize_t r = recv(s, all + got, want < room - got ? want : room - got, 0);
    if (r <= 0)
      break;
    got += (size_t)r;
    if (slow)
      usleep(300);
  }
  close(s);
  all[got] = 0;
  *n = got;
  return all;
}

static void put(const char *dir, const char *name, const char *text, int times) {
  char path[600];
  snprintf(path, sizeof(path), "%s/%s", dir, name);
  FILE *f = fopen(path, "w");
  for (int i = 0; i < times; i++)
    fputs(text, f);
  fclose(f);
}

static bool wait_for(report_state state) {
  for (int i = 0; i < 300 && report_get_state() != state; i++)
    usleep(10000);
  return report_get_state() == state;
}

static void test_page(void) {
  char root[] = "/tmp/vitamoon-report-XXXXXX", stats[64];
  THAT(mkdtemp(root) != NULL);
  snprintf(config.key_dir, sizeof(config.key_dir), "%s/", root);
  snprintf(stats, sizeof(stats), "%s/stats", root);
  mkdir(stats, 0755);
  static device_info_t pc;
  snprintf(pc.name, sizeof(pc.name), "DESKTOP-SALON");
  known_devices.devices = &pc;
  known_devices.count = 0;
  put(stats, "session-20261225-194610.txt",
      "Host DESKTOP-SALON.local at 192.0.2.44, box 203.0.113.9, card 00:00:5E:00:53:0a\n", 9000);
  put(stats, "session-20261225-194610.csv", "1000;60;59;8000\n", 60000);
  put(stats, "session-20261225-200501.txt", "second stream, 192.0.2.44\n", 1);
  put(stats, "session-20261225-210000.txt", "another session\n", 1);
  put(stats, "last_12.txt", "not a session\n", 1);

  session_entry s = session("2026-12-25 19:46", 1200);
  THAT(report_start(&s, "", "192.0.2.50") && wait_for(REPORT_WAITING));
  THAT(sscanf(report_address(), "http://192.0.2.50:%d/%15s", &port, token) == 2 && strlen(token) == 6);

  size_t n;
  char *a = ask("GET", "", &n, false);
  THAT(!strncmp(a, "HTTP/1.1 200 OK\r\n", 17) && strstr(a, "Content-Type: text/html") && strstr(a, "Celeste &lt;3") &&
       strstr(a, "</html>") && strstr(a, "/VitaMoon-20261225-1946.txt\" download"));
  THAT(strstr(a, "session-20261225-194610.csv") && strstr(a, "session-20261225-200501.txt") && !strstr(a, "210000") && !strstr(a, "last_12"));
  char *body = strstr(a, "\r\n\r\n") + 4;
  THAT(strstr(a, "Content-Length: ") && strtoul(strstr(a, "Content-Length: ") + 16, NULL, 10) == strlen(body));
  free(a);
  THAT(report_get_state() == REPORT_OPENED);

  /* a phone opens connections that it may never use: they hold nobody back */
  int idle[6];
  for (int i = 0; i < 6; i++)
    idle[i] = dial();
  a = ask("GET", "/VitaMoon-20261225-1946.txt", &n, true);
  body = strstr(a, "\r\n\r\n") + 4;
  size_t length = strtoul(strstr(a, "Content-Length: ") + 16, NULL, 10);
  THAT(length > 1000000 && length == n - (size_t)(body - a) && length == report_size());
  THAT(strstr(a, "Content-Disposition: attachment; filename=\"VitaMoon-20261225-1946.txt\""));
  THAT(strstr(body, "===== session-20261225-194610.txt =====\n") && strstr(body, "second stream, [address 1]\n") &&
       strstr(body, "\n1000;60;59;8000\n"));
  THAT(!strstr(body, "192.0.2.44") && !strstr(body, "203.0.113.9") && !strstr(body, "SALON") && !strstr(body, "5E:00") &&
       strstr(body, "Host [PC 1] at [address 1], box [address 2], card [card 3]\n"));
  free(a);
  THAT(wait_for(REPORT_SENT));
  for (int i = 0; i < 6; i++)
    close(idle[i]);

  a = ask("GET", "/session-20261225-194610.csv", &n, false);
  THAT(strstr(a, "text/csv") && n > 960000);
  free(a);
  a = ask("HEAD", "/session-20261225-194610.csv", &n, false);
  THAT(strstr(a, "Content-Length: 960000\r\n") && n < 400);
  free(a);
  a = ask("GET", "/../vitamoon.conf", &n, false);
  THAT(!strncmp(a, "HTTP/1.1 404", 12));
  free(a);
  a = ask("GET", "/session-20261225-210000.txt", &n, false);
  THAT(!strncmp(a, "HTTP/1.1 404", 12));
  free(a);
  char right[16];
  strcpy(right, token);
  strcpy(token, "aaaaaa");
  a = ask("GET", "/VitaMoon-20261225-1946.txt", &n, false);
  THAT(!strncmp(a, "HTTP/1.1 404", 12));
  free(a);
  strcpy(token, right);
  /* closed in the middle of a file that is being sent */
  int busy = dial();
  char request[100];
  snprintf(request, sizeof(request), "GET /%s/VitaMoon-20261225-1946.txt HTTP/1.1\r\n\r\n", token);
  send(busy, request, strlen(request), 0);
  usleep(50000);
  report_stop();
  close(busy);
  THAT(dial() < 0);

  s = session("2026-10-01 10:00", 1200);
  THAT(report_start(&s, "", "192.0.2.50") && wait_for(REPORT_NO_FILES));
  report_stop();
  char command[128];
  snprintf(command, sizeof(command), "rm -rf %s", root);
  THAT(system(command) == 0);
}

int main(void) {
  TEST_BEGIN("report of a session");
  test_clean();
  test_streams();
  test_request();
  test_page();
  return TEST_END();
}
