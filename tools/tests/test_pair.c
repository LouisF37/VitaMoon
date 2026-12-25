/*
 * Pairing (gs_pair in libgamestream/client.c) against an imitation of the PC's
 * side of it: the certificates exchanged, the code typed on the PC, the two
 * challenges and the signatures, as Sunshine checks them (nvhttp.cpp).
 */
#include "test.h"
#include "client.h"
#include "errors.h"
#include "http.h"
#include "mkcert.h"

#include <openssl/aes.h>
#include <openssl/pem.h>
#include <openssl/rand.h>
#include <openssl/sha.h>
#include <psp2/kernel/openpsid.h>
#include <psp2/kernel/threadmgr.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int sceKernelGetOpenPsId(SceKernelOpenPsId *id) { memset(id->id, 3, sizeof(id->id)); return 0; }
int sceKernelDelayThread(SceUInt delay) { return 0; }
void log_write(int level, const char *tag, const char *fmt, ...) {}
void vita_debug_log(const char *fmt, ...) {}
void LiInitializeServerInformation(PSERVER_INFORMATION info) { memset(info, 0, sizeof(*info)); }
void uuid_generate_random(unsigned char *uu) { memset(uu, 0x42, 16); }
void uuid_unparse(const unsigned char *uu, char *out) { strcpy(out, "42424242-4242-4242-4242-424242424242"); }
const char *LiGetLaunchUrlQueryParameters(void) { return ""; }

/* ---- the PC ---- */

static X509 *pc_cert, *vita_cert;
static EVP_PKEY *pc_key;
static unsigned char aes_key[32], pc_challenge[16], pc_secret[16], vita_hash[32];
static const char *typed;       /* the code the user types on the PC */
static bool paired, gave_up;
static int unpaired;

static const char *param(const char *url, const char *name, char *out, size_t n) {
  char key[64];
  snprintf(key, sizeof(key), "%s=", name);
  const char *p = strstr(url, key);
  if (!p)
    return NULL;
  p += strlen(key);
  size_t l = strcspn(p, "&");
  snprintf(out, n, "%.*s", (int)l, p);
  return out;
}

static int from_hex(const char *hex, unsigned char *out) {
  int n = strlen(hex) / 2;
  for (int i = 0; i < n; i++)
    sscanf(hex + i * 2, "%2hhx", &out[i]);
  return n;
}

static void to_hex(const unsigned char *in, int n, char *out) {
  for (int i = 0; i < n; i++)
    sprintf(out + i * 2, "%02x", in[i]);
}

static void ecb(int encrypt, const unsigned char *in, int n, unsigned char *out) {
  AES_KEY k;
  encrypt ? AES_set_encrypt_key(aes_key, 128, &k) : AES_set_decrypt_key(aes_key, 128, &k);
  for (int i = 0; i < n; i += 16)
    AES_ecb_encrypt(in + i, out + i, &k, encrypt);
}

static const ASN1_BIT_STRING *signature_of(X509 *cert) {
  const ASN1_BIT_STRING *s;
  X509_get0_signature(&s, NULL, cert);
  return s;
}

static void hash_of(const unsigned char *challenge, X509 *cert, const unsigned char *secret, unsigned char *out) {
  unsigned char all[16 + 256 + 16];
  memcpy(all, challenge, 16);
  memcpy(all + 16, signature_of(cert)->data, 256);
  memcpy(all + 272, secret, 16);
  SHA256(all, sizeof(all), out);
}

static int answer(PHTTP_DATA data, const char *inside) {
  char *xml = malloc(strlen(inside) + 128);
  sprintf(xml, "<?xml version=\"1.0\"?><root status_code=\"200\">%s</root>", inside);
  free(data->memory);
  data->memory = xml;
  data->size = strlen(xml);
  return GS_OK;
}

static int pc(const char *url, PHTTP_DATA data) {
  static char value[8192], hex[8192], xml[8300];
  static unsigned char bytes[4096], out[4096];
  if (strstr(url, "/serverinfo"))
    return answer(data, "<currentgame>0</currentgame><state>FREE</state><PairStatus>1</PairStatus><appversion>7.1.431.-1</appversion>"
                        "<GfeVersion>3.23</GfeVersion><HttpsPort>47984</HttpsPort><mac>a4:bb:6d:00:1f:09</mac><gputype>x</gputype>"
                        "<GsVersion>1</GsVersion><ServerCodecModeSupport>1</ServerCodecModeSupport>");
  if (strstr(url, "/unpair")) {
    unpaired++;
    return GS_FAILED;   /* Sunshine has no such page */
  }
  if (param(url, "salt", value, sizeof(value))) {
    if (gave_up)
      return GS_CANCELLED;
    unsigned char salt_pin[20];
    from_hex(value, salt_pin);
    memcpy(salt_pin + 16, typed, 4);
    SHA256(salt_pin, sizeof(salt_pin), aes_key);
    param(url, "clientcert", value, sizeof(value));
    int n = from_hex(value, bytes);
    BIO *b = BIO_new_mem_buf(bytes, n);
    X509_free(vita_cert);
    vita_cert = PEM_read_bio_X509(b, NULL, NULL, NULL);
    BIO_free(b);
    b = BIO_new(BIO_s_mem());
    PEM_write_bio_X509(b, pc_cert);
    char *pem;
    n = BIO_get_mem_data(b, &pem);
    to_hex((unsigned char *)pem, n, hex);
    BIO_free(b);
    sprintf(xml, "<paired>1</paired><plaincert>%s</plaincert>", hex);
    return answer(data, xml);
  }
  if (param(url, "clientchallenge", value, sizeof(value))) {
    unsigned char challenge[16], response[48];
    from_hex(value, bytes);
    ecb(0, bytes, 16, challenge);
    RAND_bytes(pc_secret, 16);
    RAND_bytes(pc_challenge, 16);
    hash_of(challenge, pc_cert, pc_secret, response);
    memcpy(response + 32, pc_challenge, 16);
    ecb(1, response, 48, out);
    to_hex(out, 48, hex);
    sprintf(xml, "<paired>1</paired><challengeresponse>%s</challengeresponse>", hex);
    return answer(data, xml);
  }
  if (param(url, "serverchallengeresp", value, sizeof(value))) {
    from_hex(value, bytes);
    ecb(0, bytes, 32, vita_hash);
    memcpy(out, pc_secret, 16);
    size_t n = 256;
    EVP_MD_CTX *c = EVP_MD_CTX_new();
    EVP_DigestSignInit(c, NULL, EVP_sha256(), NULL, pc_key);
    EVP_DigestSign(c, out + 16, &n, pc_secret, 16);
    EVP_MD_CTX_free(c);
    to_hex(out, 272, hex);
    sprintf(xml, "<paired>1</paired><pairingsecret>%s</pairingsecret>", hex);
    return answer(data, xml);
  }
  if (param(url, "clientpairingsecret", value, sizeof(value))) {
    unsigned char hash[32];
    from_hex(value, bytes);
    hash_of(pc_challenge, vita_cert, bytes, hash);
    EVP_PKEY *k = X509_get_pubkey(vita_cert);
    EVP_MD_CTX *c = EVP_MD_CTX_new();
    EVP_DigestVerifyInit(c, NULL, EVP_sha256(), NULL, k);
    bool good = memcmp(hash, vita_hash, 32) == 0 && EVP_DigestVerify(c, bytes + 16, 256, bytes, 16) == 1;
    EVP_MD_CTX_free(c);
    EVP_PKEY_free(k);
    return answer(data, good ? "<paired>1</paired>" : "<paired>0</paired>");
  }
  if (strstr(url, "phrase=pairchallenge")) {
    paired = strncmp(url, "https://", 8) == 0;
    return answer(data, "<paired>1</paired>");
  }
  return GS_FAILED;
}

int http_init(const char *cert_pem, const char *key_pem, int level) { return GS_OK; }
void http_cleanup(void) {}
PHTTP_DATA http_create_data(void) { return calloc(1, sizeof(HTTP_DATA)); }
void http_free_data(PHTTP_DATA d) { if (d) free(d->memory); free(d); }
int http_request(char *url, PHTTP_DATA d) { return pc(url, d); }
int http_request_timeout(char *url, PHTTP_DATA d, long t) { return pc(url, d); }
int http_request_cancelable(char *url, PHTTP_DATA d, long t, bool (*cancel)(void)) { return pc(url, d); }

int main(void) {
  TEST_BEGIN("pairing with a PC");
  char folder[] = "/tmp/vitamoon-pair-XXXXXX", path[64];
  if (!mkdtemp(folder) || !mkcert_generate(&pc_cert, &pc_key))
    return 1;
  SERVER_DATA server = {0};
  CHECK(gs_init(&server, "192.168.1.24", 47989, folder, 0, true) == GS_OK, "the PC answers");
  server.paired = false;

  typed = "1234";
  CHECK(gs_pair(&server, "1234", NULL) == GS_OK && server.paired && paired, "the right code: paired, checked over HTTPS");
  CHECK(strcmp(server.mac, "a4:bb:6d:00:1f:09") == 0 && unpaired == 0, "its network address is known from then on");
  CHECK(gs_pair(&server, "1234", NULL) == GS_WRONG_STATE, "already paired: nothing is sent");

  server.paired = false;
  typed = "9999";
  CHECK(gs_pair(&server, "1234", NULL) == GS_FAILED && !server.paired && unpaired == 1, "a wrong code is refused");
  CHECK(gs_error && strcmp(gs_error, "Pairing failed") == 0, "and says so");

  typed = "1234";
  gave_up = true;
  CHECK(gs_pair(&server, "1234", NULL) == GS_CANCELLED && !server.paired, "given up on the Vita");
  gave_up = false;
  CHECK(gs_pair(&server, "1234", NULL) == GS_OK && server.paired, "then paired at the next try");

  static const char *const files[] = {"client.pem", "key.pem", "uniqueid.dat"};
  for (int i = 0; i < 3; i++) {
    snprintf(path, sizeof(path), "%s/%s", folder, files[i]);
    unlink(path);
  }
  CHECK(rmdir(folder) == 0, "only the certificate, the key and the identifier were written");
  free((char *)server.serverInfo.serverInfoAppVersion);
  free((char *)server.serverInfo.serverInfoGfeVersion);
  free(server.gpuType);
  free(server.gsVersion);
  X509_free(pc_cert);
  X509_free(vita_cert);
  EVP_PKEY_free(pc_key);
  return TEST_END();
}
