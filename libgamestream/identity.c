/*
 * This file is part of VitaMoon (GPL-3.0, see LICENSE). See identity.h.
 */

#include "identity.h"
#include "errors.h"
#include "mkcert.h"
#include "../src/log.h"

#include <openssl/bio.h>
#include <openssl/crypto.h>
#include <openssl/pem.h>
#include <openssl/sha.h>

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include <psp2/kernel/openpsid.h>

#define CERT_FILE "client.pem"
#define KEY_FILE "key.pem"

#define PATH_LEN 512
#define MAX_FILE 16384   /* a PEM key or certificate is about 1.7 KB */

/* Not a secret: it only made the passphrase VitaMoon's own. */
static const char k_salt[] = "VitaMoon pairing key v1";

#define PASSPHRASE_LEN (SHA256_DIGEST_LENGTH * 2)

/* The passphrase of the keys that 2.0.0-beta.1 to rc.1 encrypted: SHA-256 of
 * the salt and this console's identifier, in hexadecimal. */
static bool passphrase(char out[PASSPHRASE_LEN + 1]) {
  SceKernelOpenPsId id;
  memset(&id, 0, sizeof(id));
  if (sceKernelGetOpenPsId(&id) < 0)
    return false;
  unsigned char input[sizeof(k_salt) + sizeof(id.id)], digest[SHA256_DIGEST_LENGTH];
  memcpy(input, k_salt, sizeof(k_salt));
  memcpy(input + sizeof(k_salt), id.id, sizeof(id.id));
  SHA256(input, sizeof(input), digest);
  for (int i = 0; i < SHA256_DIGEST_LENGTH; i++)
    snprintf(out + i * 2, 3, "%02x", digest[i]);
  OPENSSL_cleanse(input, sizeof(input));
  OPENSSL_cleanse(digest, sizeof(digest));
  return true;
}

/* Whether a file is there with something in it. An empty one was cut while it
 * was being made: nothing to lose, it goes. When in doubt it is there. */
static bool there(const char *path) {
  struct stat st;
  FILE *f = fopen(path, "rb");
  if (f == NULL)
    return stat(path, &st) == 0;
  bool empty = fgetc(f) == EOF && !ferror(f);
  fclose(f);
  if (!empty || stat(path, &st) != 0 || st.st_size != 0)
    return true;
  remove(path);
  return false;
}

/* A whole small file as text; the caller frees it. */
static char *read_text(const char *path) {
  FILE *f = fopen(path, "rb");
  if (f == NULL)
    return NULL;
  char *text = malloc(MAX_FILE + 1);
  if (text != NULL)
    text[fread(text, 1, MAX_FILE, f)] = 0;
  fclose(f);
  return text;
}

/* Writes a file and reads it back: true when the card holds that text. */
static bool write_checked(const char *path, const char *text) {
  FILE *f = fopen(path, "wb");
  if (f == NULL)
    return false;
  size_t length = strlen(text);
  bool written = fwrite(text, 1, length, f) == length;
  written = fclose(f) == 0 && written;
  char *back = written ? read_text(path) : NULL;
  written = back != NULL && strcmp(back, text) == 0;
  free(back);
  if (!written)
    remove(path);
  return written;
}

/* The text a memory BIO holds, as a string; the caller frees it. */
static char *bio_text(BIO *bio) {
  char *data = NULL;
  long length = BIO_get_mem_data(bio, &data);
  char *text = length > 0 ? malloc(length + 1) : NULL;
  if (text != NULL) {
    memcpy(text, data, length);
    text[length] = 0;
  }
  return text;
}

/* The key as PEM text, not encrypted. */
static char *key_to_pem(EVP_PKEY *key) {
  BIO *bio = BIO_new(BIO_s_mem());
  if (bio == NULL)
    return NULL;
  char *text = NULL;
  if (PEM_write_bio_PKCS8PrivateKey(bio, key, NULL, NULL, 0, NULL, NULL))
    text = bio_text(bio);
  BIO_free(bio);
  return text;
}

/* No passphrase to give: OpenSSL would ask for one on a terminal. */
static int no_passphrase(char *buffer, int size, int writing, void *data) {
  return -1;
}

static EVP_PKEY *key_from_pem(const char *text, const char *pass) {
  BIO *bio = BIO_new_mem_buf(text, -1);
  if (bio == NULL)
    return NULL;
  EVP_PKEY *key = PEM_read_bio_PrivateKey(bio, NULL, pass ? NULL : no_passphrase, (void *)pass);
  BIO_free(bio);
  return key;
}

static X509 *cert_from_pem(const char *text) {
  BIO *bio = BIO_new_mem_buf(text, -1);
  if (bio == NULL)
    return NULL;
  X509 *cert = PEM_read_bio_X509(bio, NULL, NULL, NULL);
  BIO_free(bio);
  return cert;
}

/* A key encrypted by 2.0.0-beta.1 to rc.1, put back in clear so that every
 * version can read it. The new file is on the card, read back, before the old
 * one goes; if anything fails the encrypted one stays, which is still read. */
static bool put_in_clear(const char *key_path, const char *clear) {
  char next[PATH_LEN + 8];
  snprintf(next, sizeof(next), "%s.new", key_path);
  if (!write_checked(next, clear))
    return false;
  remove(key_path);   /* the Vita does not rename over an existing file */
  return rename(next, key_path) == 0;
}

/* The pair in the folder. Reading a key in clear writes nothing at all. */
static bool load_pair(const char *cert_path, const char *key_path, gs_identity *out) {
  char next[PATH_LEN + 8];
  snprintf(next, sizeof(next), "%s.new", key_path);
  if (!there(key_path) && there(next))
    rename(next, key_path);   /* put_in_clear() was cut between its two last steps */

  char *key_text = read_text(key_path);
  bool encrypted = key_text != NULL && strstr(key_text, "ENCRYPTED") != NULL;
  out->cert_pem = read_text(cert_path);
  if (out->cert_pem != NULL)
    out->cert = cert_from_pem(out->cert_pem);
  if (key_text != NULL) {
    char pass[PASSPHRASE_LEN + 1];
    bool have_pass = encrypted && passphrase(pass);
    out->key = key_from_pem(key_text, have_pass ? pass : NULL);
    OPENSSL_cleanse(pass, sizeof(pass));
  }
  free(key_text);
  if (out->cert == NULL || out->key == NULL || X509_check_private_key(out->cert, out->key) != 1) {
    LOGE("pair", "the pairing files of this PC cannot be used: certificate %s, key %s; left as they are",
         out->cert ? "read" : "not read", out->key ? "read" : encrypted ? "encrypted, not read" : "not read");
    return false;
  }
  out->key_pem = key_to_pem(out->key);
  if (out->key_pem == NULL)
    return false;
  if (encrypted)
    LOGI("pair", "key encrypted by an earlier 2.0: %s",
         put_in_clear(key_path, out->key_pem) ? "in clear again" : "not written in clear this time");
  return true;
}

/* A new pair. The certificate takes its place last: as long as it is not
 * there, nothing was ever paired with what the folder holds. */
static bool make_pair(const char *cert_path, const char *key_path, gs_identity *out) {
  LOGI("pair", "making the certificate of this Vita for a PC");
  if (!mkcert_generate(&out->cert, &out->key))
    return false;
  BIO *bio = BIO_new(BIO_s_mem());
  if (bio != NULL && PEM_write_bio_X509(bio, out->cert))
    out->cert_pem = bio_text(bio);
  BIO_free(bio);
  out->key_pem = key_to_pem(out->key);
  if (out->cert_pem == NULL || out->key_pem == NULL)
    return false;

  char cert_tmp[PATH_LEN + 8], key_tmp[PATH_LEN + 8], key_old[PATH_LEN + 8];
  snprintf(cert_tmp, sizeof(cert_tmp), "%s.tmp", cert_path);
  snprintf(key_tmp, sizeof(key_tmp), "%s.tmp", key_path);
  snprintf(key_old, sizeof(key_old), "%s.old", key_path);
  if (!write_checked(cert_tmp, out->cert_pem) || !write_checked(key_tmp, out->key_pem))
    return false;
  if (there(key_path)) {   /* a key without its certificate: of no use, set aside all the same */
    remove(key_old);
    if (rename(key_path, key_old) != 0)
      return false;
  }
  return rename(key_tmp, key_path) == 0 && rename(cert_tmp, cert_path) == 0;
}

int gs_identity_load(const char *folder, gs_identity *out) {
  char cert_path[PATH_LEN], key_path[PATH_LEN];
  snprintf(cert_path, sizeof(cert_path), "%s/%s", folder, CERT_FILE);
  snprintf(key_path, sizeof(key_path), "%s/%s", folder, KEY_FILE);

  memset(out, 0, sizeof(*out));
  int ret = GS_OK;
  if (there(cert_path))
    ret = load_pair(cert_path, key_path, out) ? GS_OK : GS_BAD_KEY;
  else if (!make_pair(cert_path, key_path, out))
    ret = GS_FAILED;
  if (ret != GS_OK)
    gs_identity_free(out);
  return ret;
}

void gs_identity_free(gs_identity *identity) {
  X509_free(identity->cert);
  EVP_PKEY_free(identity->key);
  free(identity->cert_pem);
  if (identity->key_pem != NULL)
    OPENSSL_cleanse(identity->key_pem, strlen(identity->key_pem));
  free(identity->key_pem);
  memset(identity, 0, sizeof(*identity));
}
