/*
 * The pairing key on the memory card (libgamestream/identity.c): made once,
 * encrypted, read again, a key in clear of an earlier version taken over, and
 * a key of another Vita replaced.
 */
#include "test.h"
#include "../../libgamestream/identity.h"
#include "../../libgamestream/errors.h"

#include <openssl/pem.h>
#include <psp2/kernel/openpsid.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int console = 1;
static bool no_id;

int sceKernelGetOpenPsId(SceKernelOpenPsId *id) {
  if (no_id)
    return -1;
  memset(id->id, console, sizeof(id->id));
  return 0;
}
void log_write(int level, const char *tag, const char *fmt, ...) {}

static char folder[] = "/tmp/vitamoon-identity-XXXXXX";

static const char *path(const char *name) {
  static char p[256];
  snprintf(p, sizeof(p), "%s/%s", folder, name);
  return p;
}

static char *read_all(const char *name) {
  static char text[8192];
  FILE *f = fopen(path(name), "rb");
  if (!f)
    return NULL;
  text[fread(text, 1, sizeof(text) - 1, f)] = 0;
  fclose(f);
  return text;
}

static void write_all(const char *name, const char *text) {
  FILE *f = fopen(path(name), "wb");
  fputs(text, f);
  fclose(f);
}

static bool encrypted(void) {
  const char *text = read_all("key.pem");
  return text && strstr(text, "BEGIN ENCRYPTED PRIVATE KEY") != NULL;
}

int main(void) {
  TEST_BEGIN("pairing key");
  if (!mkdtemp(folder))
    return 1;
  gs_identity a, b;

  CHECK(gs_identity_load(folder, &a) == GS_OK && a.cert && a.key, "made when the folder is empty");
  CHECK(encrypted(), "the key on the card is encrypted");
  CHECK(strstr(a.key_pem, "BEGIN PRIVATE KEY") != NULL, "in memory it is ready for the requests");
  char *cert = strdup(a.cert_pem);

  CHECK(gs_identity_load(folder, &b) == GS_OK && strcmp(b.cert_pem, cert) == 0 && strcmp(b.key_pem, a.key_pem) == 0,
        "read again: the same pair, the PC stays paired");
  gs_identity_free(&b);

  /* VitaMoon 1.x: the key in clear, and client.p12 */
  write_all("key.pem", a.key_pem);
  write_all("client.p12", "x");
  CHECK(gs_identity_load(folder, &b) == GS_OK && strcmp(b.cert_pem, cert) == 0, "a key in clear of 1.x is taken over");
  CHECK(encrypted() && access(path("client.p12"), F_OK) != 0, "then encrypted, and the unused copy in clear removed");
  gs_identity_free(&b);

  /* stopped while the key was being replaced */
  rename(path("key.pem"), path("key.pem.new")) == 0 ? (void)0 : abort();
  CHECK(gs_identity_load(folder, &b) == GS_OK && strcmp(b.cert_pem, cert) == 0, "a replacement cut short is finished");
  gs_identity_free(&b);

  /* the console does not give its identifier: the key it cannot read is made again, in clear */
  write_all("key.pem", a.key_pem);
  no_id = true;
  CHECK(gs_identity_load(folder, &b) == GS_OK && strcmp(b.cert_pem, cert) == 0 && !encrypted(),
        "no identifier: a key in clear stays usable, in clear");
  gs_identity_free(&b);
  no_id = false;
  CHECK(gs_identity_load(folder, &b) == GS_OK && encrypted(), "encrypted once the identifier is back");
  gs_identity_free(&b);

  /* the card moved to another Vita */
  console = 2;
  CHECK(gs_identity_load(folder, &b) == GS_OK && strcmp(b.cert_pem, cert) != 0, "another Vita: a new pair, not the old one");
  gs_identity_free(&b);

  write_all("client.pem", "damaged");
  CHECK(gs_identity_load(folder, &b) == GS_OK && b.cert != NULL, "a damaged certificate is made again");
  gs_identity_free(&b);

  gs_identity_free(&a);
  free(cert);
  unlink(path("client.pem"));
  unlink(path("key.pem"));
  CHECK(rmdir(folder) == 0, "nothing else is left in the folder");
  return TEST_END();
}
