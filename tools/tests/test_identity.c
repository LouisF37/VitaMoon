/*
 * The pairing key on the memory card (libgamestream/identity.c): made once,
 * read again without a single write, never replaced when it cannot be read,
 * and a key encrypted by 2.0.0-beta.1 to rc.1 put back in clear.
 */
#include "test.h"
#include "../../libgamestream/identity.h"
#include "../../libgamestream/errors.h"

#include <openssl/pem.h>
#include <openssl/sha.h>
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
  static char p[4][256];
  static int turn;
  char *here = p[turn++ % 4];
  snprintf(here, sizeof(p[0]), "%s/%s", folder, name);
  return here;
}

static bool there(const char *name) {
  return access(path(name), F_OK) == 0;
}

/* A file as text, to free; "" when there is none. */
static char *text_of(const char *name) {
  char *text = calloc(1, 8192);
  FILE *f = fopen(path(name), "rb");
  if (f) {
    text[fread(text, 1, 8191, f)] = 0;
    fclose(f);
  }
  return text;
}

static bool holds(const char *name, const char *text) {
  char *now = text_of(name);
  bool same = strcmp(now, text) == 0;
  free(now);
  return same;
}

static void write_all(const char *name, const char *text) {
  FILE *f = fopen(path(name), "wb");
  fputs(text, f);
  fclose(f);
}

static void clean(void) {
  static const char *const names[] = {"client.pem", "key.pem", "client.p12", "key.pem.new", "key.pem.old",
                                      "key.pem.tmp", "client.pem.tmp"};
  for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
    unlink(path(names[i]));
}

/* The key as 2.0.0-beta.1 to rc.1 wrote it: that code, kept here. */
static char *as_rc1(EVP_PKEY *key, int of_console) {
  static const char salt[] = "VitaMoon pairing key v1";
  unsigned char input[sizeof(salt) + 16], digest[SHA256_DIGEST_LENGTH];
  memcpy(input, salt, sizeof(salt));
  memset(input + sizeof(salt), of_console, 16);
  SHA256(input, sizeof(input), digest);
  char pass[SHA256_DIGEST_LENGTH * 2 + 1];
  for (int i = 0; i < SHA256_DIGEST_LENGTH; i++)
    snprintf(pass + i * 2, 3, "%02x", digest[i]);
  BIO *bio = BIO_new(BIO_s_mem());
  PEM_write_bio_PKCS8PrivateKey(bio, key, EVP_aes_256_cbc(), pass, SHA256_DIGEST_LENGTH * 2, NULL, NULL);
  char *data = NULL, *text = calloc(1, 8192);
  long n = BIO_get_mem_data(bio, &data);
  memcpy(text, data, n);
  BIO_free(bio);
  return text;
}

/* The key as 1.x wrote it (mkcert_save). */
static char *as_1x(EVP_PKEY *key) {
  FILE *f = fopen(path("x"), "wb");
  PEM_write_PrivateKey(f, key, NULL, NULL, 0, NULL, NULL);
  fclose(f);
  char *text = text_of("x");
  unlink(path("x"));
  return text;
}

/* As 1.7 reads the pair: the files alone, no passphrase. */
static bool read_by_1x(const char *cert_wanted) {
  FILE *f = fopen(path("client.pem"), "r");
  X509 *cert = f ? PEM_read_X509(f, NULL, NULL, NULL) : NULL;
  if (f)
    fclose(f);
  f = fopen(path("key.pem"), "r");
  EVP_PKEY *key = f ? PEM_read_PrivateKey(f, NULL, NULL, "") : NULL;
  if (f)
    fclose(f);
  bool good = cert && key && X509_check_private_key(cert, key) == 1 && holds("client.pem", cert_wanted);
  X509_free(cert);
  EVP_PKEY_free(key);
  return good;
}

int main(void) {
  TEST_BEGIN("pairing key");
  if (!mkdtemp(folder))
    return 1;
  gs_identity a, b;

  /* a PC never paired */
  CHECK(gs_identity_load(folder, &a) == GS_OK && a.cert && a.key, "made when the folder is empty");
  char *cert = text_of("client.pem"), *key = text_of("key.pem");
  CHECK(strncmp(key, "-----BEGIN PRIVATE KEY-----", 27) == 0 && strcmp(key, a.key_pem) == 0, "the key is in clear, as in 1.x");
  CHECK(read_by_1x(cert), "1.7 can read what 2.0 made");
  CHECK(!there("key.pem.tmp") && !there("client.pem.tmp") && !there("client.p12"), "nothing else is left");
  char *old_way = as_1x(a.key);
  CHECK(strcmp(old_way, key) == 0, "the same text as 1.x would have written");

  /* a PC paired with 1.7: its two files, and the unused client.p12 */
  write_all("client.p12", "x");
  chmod(path("client.pem"), 0400);
  chmod(path("key.pem"), 0400);
  struct stat before, after;
  stat(path("key.pem"), &before);
  CHECK(gs_identity_load(folder, &b) == GS_OK && strcmp(b.cert_pem, cert) == 0 && strcmp(b.key_pem, key) == 0,
        "a pairing of 1.7: the same pair, the PC stays paired");
  gs_identity_free(&b);
  stat(path("key.pem"), &after);
  CHECK(before.st_ino == after.st_ino && before.st_mtime == after.st_mtime && holds("key.pem", key) && holds("client.pem", cert),
        "its files are not written");
  CHECK(holds("client.p12", "x"), "nor is anything removed");
  no_id = true;
  CHECK(gs_identity_load(folder, &b) == GS_OK, "the console's identifier is not needed");
  gs_identity_free(&b);
  no_id = false;
  console = 2;
  CHECK(gs_identity_load(folder, &b) == GS_OK && holds("key.pem", key), "nor does the card have to stay in the same Vita");
  gs_identity_free(&b);
  console = 1;
  chmod(path("client.pem"), 0600);
  chmod(path("key.pem"), 0600);

  /* a PC opened with 2.0.0-beta.1 to rc.1: the key encrypted */
  char *locked = as_rc1(a.key, 1);
  CHECK(strstr(locked, "BEGIN ENCRYPTED PRIVATE KEY") != NULL, "(the key of rc.1 is encrypted)");
  write_all("key.pem", locked);
  CHECK(!read_by_1x(cert), "(which 1.7 cannot read)");
  CHECK(gs_identity_load(folder, &b) == GS_OK && strcmp(b.cert_pem, cert) == 0 && strcmp(b.key_pem, key) == 0,
        "a key encrypted by rc.1 is read");
  gs_identity_free(&b);
  CHECK(holds("key.pem", key) && read_by_1x(cert) && !there("key.pem.new"), "and put in clear: 1.7 reads it again");

  /* cut between the two last steps of that */
  rename(path("key.pem"), path("key.pem.new"));
  CHECK(gs_identity_load(folder, &b) == GS_OK && strcmp(b.cert_pem, cert) == 0 && holds("key.pem", key), "cut in the middle, it is finished");
  gs_identity_free(&b);

  /* the new file cannot be written: a folder has its name */
  write_all("key.pem", locked);
  mkdir(path("key.pem.new"), 0700);
  CHECK(gs_identity_load(folder, &b) == GS_OK && strcmp(b.key_pem, key) == 0 && holds("key.pem", locked),
        "not written in clear: the encrypted one stays, and serves");
  gs_identity_free(&b);
  rmdir(path("key.pem.new"));

  /* what cannot be read is never replaced */
  char *other = as_rc1(a.key, 2);
  write_all("key.pem", other);
  CHECK(gs_identity_load(folder, &b) == GS_BAD_KEY && !b.cert && !b.key_pem, "a key encrypted on another Vita: said, not replaced");
  CHECK(holds("key.pem", other) && holds("client.pem", cert), "its files are as they were");
  write_all("key.pem", locked);
  no_id = true;
  CHECK(gs_identity_load(folder, &b) == GS_BAD_KEY && holds("key.pem", locked), "encrypted, and no identifier: the same");
  no_id = false;
  write_all("key.pem", "damaged");
  CHECK(gs_identity_load(folder, &b) == GS_BAD_KEY && holds("key.pem", "damaged") && holds("client.pem", cert), "a damaged key: the same");
  unlink(path("key.pem"));
  CHECK(gs_identity_load(folder, &b) == GS_BAD_KEY && !there("key.pem") && holds("client.pem", cert), "a key that is missing: the same");
  write_all("key.pem", key);
  write_all("client.pem", "damaged");
  CHECK(gs_identity_load(folder, &b) == GS_BAD_KEY && holds("client.pem", "damaged") && holds("key.pem", key), "a damaged certificate: the same");
  write_all("client.pem", cert);
  CHECK(gs_identity_load(folder, &b) == GS_OK && strcmp(b.cert_pem, cert) == 0, "put right again, it serves again");
  gs_identity_free(&b);

  /* a first pairing cut while its files were being made */
  unlink(path("client.pem"));
  CHECK(gs_identity_load(folder, &b) == GS_OK && strcmp(b.cert_pem, cert) != 0, "no certificate, so never paired: a new pair");
  CHECK(holds("key.pem.old", key), "the key found alone is set aside, not lost");
  gs_identity_free(&b);
  clean();
  write_all("client.pem", "");
  write_all("key.pem", "");
  CHECK(gs_identity_load(folder, &b) == GS_OK && read_by_1x(b.cert_pem), "empty files: a new pair");
  gs_identity_free(&b);

  /* no folder to write in */
  CHECK(gs_identity_load("/tmp/vitamoon-no-such-folder", &b) == GS_FAILED && !b.cert, "a pair that cannot be written is not used");

  gs_identity_free(&a);
  free(cert);
  free(key);
  free(old_way);
  free(locked);
  free(other);
  clean();
  CHECK(rmdir(folder) == 0, "nothing else is left in the folder");
  return TEST_END();
}
