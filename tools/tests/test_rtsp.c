/*
 * The exchanges that start a stream (third_party/moonlight-common-c,
 * RtspConnection.c, the library's own file) against a PC that answers at once
 * and closes the connection late, as seen in the logs: an exchange must last as
 * long as the answer, not as long as the connection.
 */
#include <pthread.h>
#include <openssl/evp.h>

#include "RtspConnection.c"
#include "test.h"

/* ---------------- what the file expects from the rest ---------------- */

STREAM_CONFIGURATION StreamConfig;
CONNECTION_LISTENER_CALLBACKS ListenerCallbacks;
struct sockaddr_storage RemoteAddr, LocalAddr;
SOCKADDR_LEN AddrLen;
int AppVersionQuad[4] = {7, 1, 431, -1};
uint16_t RtspPortNumber, ControlPortNumber, AudioPortNumber, VideoPortNumber;
volatile bool ConnectionInterrupted;
char *RemoteAddrString;
AUDIO_RENDERER_CALLBACKS AudioCallbacks;
OPUS_MULTISTREAM_CONFIGURATION NormalQualityOpusConfig, HighQualityOpusConfig;
bool HighQualitySurroundSupported, HighQualitySurroundEnabled, ReferenceFrameInvalidationSupported, AudioEncryptionEnabled;
int NegotiatedVideoFormat;
uint32_t SunshineFeatureFlags;
uint32_t EncryptionFeaturesSupported;
uint32_t EncryptionFeaturesRequested;
uint32_t EncryptionFeaturesEnabled;
SS_PING AudioPingPayload;
SS_PING VideoPingPayload;
uint32_t ControlConnectData;
int serviceEnetHost(ENetHost *client, ENetEvent *event, enet_uint32 ms) {
  return 0;
}
int notifyAudioPortNegotiationComplete(void) {
  return 0;
}
char *getSdpPayloadForStreamConfig(int version, int *length) {
  return NULL;
}
static char last_log[256];
static void log_message(const char *format, ...) {
  va_list va;
  va_start(va, format);
  vsnprintf(last_log, sizeof(last_log), format, va);
  va_end(va);
}

void *extendBuffer(void *ptr, size_t size) {
  return realloc(ptr, size);
}

/* ---------------- the PC ---------------- */

typedef struct {
  const char *answer;    /* in clear */
  size_t length;
  int first_ms;          /* before it answers */
  int cut_at, cut_ms;    /* the answer in two parts, this long apart */
  int close_ms;          /* the connection is closed this long after */
  bool excess;           /* one byte too many */
} pc_answer;

static int listener;
static pc_answer next_answer;
static uint8_t key[16] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};

static size_t seal(const char *text, size_t n, uint8_t *out) {
  static uint32_t seq = 0;
  seq++;
  uint8_t iv[12] = {(uint8_t)seq, (uint8_t)(seq >> 8), 0, 0, 0, 0, 0, 0, 0, 0, 'H', 'R'};
  ENC_RTSP_HEADER *h = (ENC_RTSP_HEADER *)out;
  h->typeAndLength = htonl(ENCRYPTED_RTSP_BIT | (uint32_t)n);
  h->sequenceNumber = htonl(seq);
  int done = 0;
  EVP_CIPHER_CTX *c = EVP_CIPHER_CTX_new();
  EVP_EncryptInit_ex(c, EVP_aes_128_gcm(), NULL, NULL, NULL);
  EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_SET_IVLEN, 12, NULL);
  EVP_EncryptInit_ex(c, NULL, NULL, key, iv);
  EVP_EncryptUpdate(c, out + sizeof(*h), &done, (const uint8_t *)text, (int)n);
  EVP_EncryptFinal_ex(c, out + sizeof(*h) + done, &done);
  EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_GET_TAG, 16, h->tag);
  EVP_CIPHER_CTX_free(c);
  return n + sizeof(*h);
}

static void *pc_main(void *arg) {
  (void)arg;
  int s = accept(listener, NULL, NULL);
  pc_answer a = next_answer;
  char in[4096];
  if (recv(s, in, sizeof(in), 0) <= 0)
    return NULL;
  static uint8_t out[80000];
  size_t n = a.length;
  if (encryptedRtspEnabled)
    n = seal(a.answer, a.length, out);
  else
    memcpy(out, a.answer, a.length);
  if (a.excess)
    out[n++] = 0;
  usleep(a.first_ms * 1000);
  size_t cut = a.cut_at > 0 ? (size_t)a.cut_at : n;
  send(s, out, cut, MSG_NOSIGNAL);
  if (cut < n) {
    usleep(a.cut_ms * 1000);
    send(s, out + cut, n - cut, MSG_NOSIGNAL);
  }
  usleep(a.close_ms * 1000);
  close(s);
  return NULL;
}

/* One exchange: how long it took, and what was understood. */
static bool exchange(pc_answer a, bool payload, unsigned *ms, RTSP_MESSAGE *response) {
  pthread_t t;
  RTSP_MESSAGE request;
  int error = 0;
  next_answer = a;
  pthread_create(&t, NULL, pc_main, NULL);
  initializeRtspRequest(&request, "SETUP", "streamid=audio");
  uint64_t start = PltGetMillis();
  bool ok = transactRtspMessage(&request, response, payload, &error);
  *ms = (unsigned)(PltGetMillis() - start);
  freeMessage(&request);
  pthread_join(t, NULL);
  return ok;
}

int main(void) {
  TEST_BEGIN("start of a stream");
  ListenerCallbacks.logMessage = log_message;
  struct sockaddr_in at = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  socklen_t n = sizeof(at);
  listener = socket(AF_INET, SOCK_STREAM, 0);
  bind(listener, (struct sockaddr *)&at, n);
  listen(listener, 4);
  getsockname(listener, (struct sockaddr *)&at, &n);
  memcpy(&RemoteAddr, &at, sizeof(at));
  AddrLen = sizeof(at);
  RtspPortNumber = ntohs(at.sin_port);
  memcpy(StreamConfig.remoteInputAesKey, key, sizeof(key));
  encryptionCtx = PltCreateCryptoContext();
  decryptionCtx = PltCreateCryptoContext();
  useEnet = false;
  strcpy(urlAddr, "127.0.0.1");

  static const char k_ok[] = "RTSP/1.0 200 OK\r\nCSeq: 1\r\nTransport: server_port=48000\r\n\r\n";
  RTSP_MESSAGE r;
  unsigned ms;
  char what[160];

  encryptedRtspEnabled = true;
  bool ok = exchange((pc_answer){k_ok, sizeof(k_ok) - 1, 0, 0, 0, 1200, false}, false, &ms, &r);
  snprintf(what, sizeof(what), "a PC that closes 1.2 s after its answer: the exchange takes %u ms", ms);
  CHECK(ok && ms < 300 && r.message.response.statusCode == 200, what);
  CHECK(ok && !strcmp(getOptionContent(r.options, "Transport"), "server_port=48000"), "and the answer is whole");
  if (ok) freeMessage(&r);
  CHECK(!strncmp(last_log, "RTSP SETUP: connected in ", 25), "its time is in the log");

  ok = exchange((pc_answer){k_ok, sizeof(k_ok) - 1, 150, 0, 0, 0, false}, false, &ms, &r);
  CHECK(ok && ms >= 140, "a PC that answers late is waited for");
  if (ok) freeMessage(&r);
  ok = exchange((pc_answer){k_ok, sizeof(k_ok) - 1, 0, 10, 100, 1000, false}, false, &ms, &r);
  CHECK(ok && ms >= 90 && ms < 600, "an answer cut in its very length: the rest is waited for");
  if (ok) freeMessage(&r);
  ok = exchange((pc_answer){k_ok, sizeof(k_ok) - 1, 0, 40, 100, 1000, false}, false, &ms, &r);
  CHECK(ok && ms >= 90 && ms < 600, "an answer cut in its text too");
  if (ok) freeMessage(&r);

  static char big[60000];
  int head = snprintf(big, sizeof(big), "RTSP/1.0 200 OK\r\nCSeq: 1\r\n\r\n");
  memset(big + head, 'a', sizeof(big) - 1 - head);
  ok = exchange((pc_answer){big, sizeof(big) - 1, 0, 30000, 50, 1000, false}, true, &ms, &r);
  CHECK(ok && ms < 600 && r.payload && strlen(r.payload) == strlen(big + head), "a long answer with a payload: whole, not waited for");
  if (ok) freeMessage(&r);
  ok = exchange((pc_answer){k_ok, sizeof(k_ok) - 1, 0, 0, 0, 0, true}, false, &ms, &r);
  CHECK(!ok, "an answer longer than it says is refused, as before");

  /* in clear (GeForce Experience, old Sunshine) */
  encryptedRtspEnabled = false;
  ok = exchange((pc_answer){k_ok, sizeof(k_ok) - 1, 0, 0, 0, 1000, false}, false, &ms, &r);
  CHECK(ok && ms < 300, "in clear, without a payload: the empty line ends it");
  if (ok) freeMessage(&r);
  ok = exchange((pc_answer){k_ok, sizeof(k_ok) - 1, 0, 20, 100, 1000, false}, false, &ms, &r);
  CHECK(ok && ms >= 90 && ms < 600 && !strcmp(getOptionContent(r.options, "Transport"), "server_port=48000"),
        "in clear, cut in two: whole");
  if (ok) freeMessage(&r);
  ok = exchange((pc_answer){big, sizeof(big) - 1, 0, head, 100, 200, false}, true, &ms, &r);
  CHECK(ok && ms >= 290 && strlen(r.payload) == strlen(big + head), "in clear, with a payload: until the PC closes, as before");
  if (ok) freeMessage(&r);

  PltDestroyCryptoContext(encryptionCtx);
  PltDestroyCryptoContext(decryptionCtx);
  close(listener);
  return TEST_END();
}
