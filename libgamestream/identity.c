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

#include <psp2/kernel/openpsid.h>

#define CERT_FILE "client.pem"
#define KEY_FILE "key.pem"
/* The pair again, in clear, in a format nothing reads: written up to 1.7. */
#define OLD_P12_FILE "client.p12"

#define PATH_LEN 512
#define MAX_FILE 16384   /* a PEM key or certificate is about 1.7 KB */

/* Not a secret: it only makes the passphrase VitaMoon's own. */
static const char k_salt[] = "VitaMoon pairing key v1";

#define PASSPHRASE_LEN (SHA256_DIGEST_LENGTH * 2)

/* SHA-256 of the salt and this console's identifier, in hexadecimal. */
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

/* A whole small file as text; the caller frees it. */
static char *read_text(const char *path) {
  FILE *f = fopen(path, "rb");
  if (f == NULL) {
    // Stopped between the two steps of write_text(): the new file is whole.
    char temporary[PATH_LEN + 8];
    snprintf(temporary, sizeof(temporary), "%s.new", path);
    if (rename(temporary, path) == 0)
      f = fopen(path, "rb");
  }
  if (f == NULL)
    return NULL;
  char *text = malloc(MAX_FILE + 1);
  if (text != NULL)
    text[fread(text, 1, MAX_FILE, f)] = 0;
  fclose(f);
  return text;
}

/* Written next to the file, then put in its place: a crash or a full card never
 * leaves half a key (read_text() finishes the job after a crash). */
static bool write_text(const char *path, const char *text) {
  char temporary[PATH_LEN + 8];
  snprintf(temporary, sizeof(temporary), "%s.new", path);
  FILE *f = fopen(temporary, "wb");
  if (f == NULL)
    return false;
  size_t length = strlen(text);
  bool written = fwrite(text, 1, length, f) == length;
  written = fclose(f) == 0 && written;
  if (written) {
    remove(path);   /* the Vita does not rename over an existing file */
    written = rename(temporary, path) == 0;
  }
  if (!written)
    remove(temporary);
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

/* The key as PEM text, encrypted when a passphrase is given. */
static char *key_to_pem(EVP_PKEY *key, const char *pass) {
  BIO *bio = BIO_new(BIO_s_mem());
  if (bio == NULL)
    return NULL;
  char *text = NULL;
  if (PEM_write_bio_PKCS8PrivateKey(bio, key, pass ? EVP_aes_256_cbc() : NULL, (char *)pass,
                                    pass ? PASSPHRASE_LEN : 0, NULL, NULL))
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

/* Encrypted; in clear only on a console that does not give its identifier. */
static bool save_key(const char *path, EVP_PKEY *key) {
  char pass[PASSPHRASE_LEN + 1];
  bool can_encrypt = passphrase(pass);
  if (!can_encrypt)
    LOGW("pair", "console identifier not available: the key is kept in clear");
  char *text = key_to_pem(key, can_encrypt ? pass : NULL);
  OPENSSL_cleanse(pass, sizeof(pass));
  bool saved = text != NULL && write_text(path, text);
  free(text);
  return saved;
}

static bool load_pair(const char *cert_path, const char *key_path, gs_identity *out) {
  char pass[PASSPHRASE_LEN + 1];
  bool have_pass = passphrase(pass);
  char *key_text = read_text(key_path);
  bool in_clear = key_text != NULL && strstr(key_text, "ENCRYPTED") == NULL;
  out->cert_pem = read_text(cert_path);
  if (out->cert_pem != NULL)
    out->cert = cert_from_pem(out->cert_pem);
  if (key_text != NULL)
    out->key = key_from_pem(key_text, have_pass ? pass : NULL);
  free(key_text);
  OPENSSL_cleanse(pass, sizeof(pass));
  if (out->cert == NULL || out->key == NULL || X509_check_private_key(out->cert, out->key) != 1)
    return false;
  if (in_clear && have_pass)
    LOGI("pair", "key of an earlier version: %s", save_key(key_path, out->key) ? "now encrypted" : "could not be encrypted");
  return true;
}

static bool make_pair(const char *cert_path, const char *key_path, gs_identity *out) {
  LOGI("pair", "making the certificate of this Vita for a PC");
  if (!mkcert_generate(&out->cert, &out->key))
    return false;
  BIO *bio = BIO_new(BIO_s_mem());
  if (bio != NULL && PEM_write_bio_X509(bio, out->cert))
    out->cert_pem = bio_text(bio);
  BIO_free(bio);
  return out->cert_pem != NULL && write_text(cert_path, out->cert_pem) && save_key(key_path, out->key);
}

int gs_identity_load(const char *folder, gs_identity *out) {
  char cert_path[PATH_LEN], key_path[PATH_LEN], old_path[PATH_LEN];
  snprintf(cert_path, sizeof(cert_path), "%s/%s", folder, CERT_FILE);
  snprintf(key_path, sizeof(key_path), "%s/%s", folder, KEY_FILE);
  snprintf(old_path, sizeof(old_path), "%s/%s", folder, OLD_P12_FILE);

  memset(out, 0, sizeof(*out));
  if (!load_pair(cert_path, key_path, out)) {
    bool there = out->cert_pem != NULL;
    gs_identity_free(out);
    if (there)
      LOGW("pair", "certificate or key damaged, or made on another Vita: made again, the PC will ask for a pairing");
    if (!make_pair(cert_path, key_path, out)) {
      gs_identity_free(out);
      return GS_FAILED;
    }
  }
  remove(old_path);
  out->key_pem = key_to_pem(out->key, NULL);
  if (out->key_pem == NULL) {
    gs_identity_free(out);
    return GS_FAILED;
  }
  return GS_OK;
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
