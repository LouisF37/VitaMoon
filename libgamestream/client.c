/*
 * This file is part of Moonlight Embedded.
 *
 * Copyright (C) 2015-2017 Iwan Timmer
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Moonlight is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Moonlight; if not, see <http://www.gnu.org/licenses/>.
 */

#include "http.h"
#include "xml.h"
#include "identity.h"
#include "client.h"
#include "url.h"
#include "errors.h"
#include "limits.h"

#include <Limelight.h>

#include <sys/stat.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <arpa/inet.h>
#include <uuid.h>
#include <openssl/sha.h>
#include <openssl/aes.h>
#include <openssl/rand.h>
#include <openssl/evp.h>
#include <openssl/x509.h>
#include <openssl/pem.h>
#include <openssl/err.h>

#include "../src/debug.h"
#include "../src/text.h"
#include <psp2/kernel/threadmgr.h> // sceKernelDelayThread

#define UNIQUE_FILE_NAME "uniqueid.dat"

//
#define printf vita_debug_log
//

#define UNIQUEID_BYTES 8
#define UNIQUEID_CHARS (UNIQUEID_BYTES*2)

static char unique_id[UNIQUEID_CHARS+1];
// Name the PC shows for this Vita (Sunshine lists paired clients by it), kept
// URL-encoded as it goes straight into the pairing query string. Every request
// used to send "roth", a codename inherited from the first GameStream clients
// (juanjsebgarcia/vita-moonlight, commit d6e9859).
#define DEFAULT_DEVICE_NAME "PS%20Vita"
static char device_name[256] = DEFAULT_DEVICE_NAME;
/* Certificate and key of this Vita for the PC opened last (identity.h). */
static gs_identity identity;
static char cert_hex[4096];

const char* gs_error;
int gs_status_code;

#define LEN_AS_HEX_STR(x) ((x) * 2 + 1)
#define SIZEOF_AS_HEX_STR(x) LEN_AS_HEX_STR(sizeof(x))

#define UUID_STRLEN 37

#define SIGNATURE_LEN 256

#define PATH_LEN 1024

static int mkdirtree(const char* directory) {
  char buffer[PATH_LEN];
  char* p = buffer;

  // The passed in string could be a string literal
  // so we must copy it first
  TEXT_SET(buffer, directory);

  while (*p != 0) {
    // Find the end of the path element
    do {
      p++;
    } while (*p != 0 && *p != '/');

    char oldChar = *p;
    *p = 0;

    // Create the directory if it doesn't exist already
    if (mkdir(buffer, 0775) == -1 && errno != EEXIST) {
        return -1;
    }

    *p = oldChar;
  }

  return 0;
}

static int load_unique_id(const char* keyDirectory) {
  char uniqueFilePath[PATH_LEN];
  snprintf(uniqueFilePath, PATH_LEN, "%s/%s", keyDirectory, UNIQUE_FILE_NAME);

  FILE *fd = fopen(uniqueFilePath, "r");
  if (fd == NULL || fread(unique_id, 1, UNIQUEID_CHARS, fd) != UNIQUEID_CHARS) {
    snprintf(unique_id,UNIQUEID_CHARS+1,"0123456789ABCDEF");

    if (fd)
      fclose(fd);
    fd = fopen(uniqueFilePath, "w");
    if (fd == NULL)
      return GS_FAILED;

    fwrite(unique_id, UNIQUEID_CHARS, 1, fd);
  }
  fclose(fd);
  unique_id[UNIQUEID_CHARS] = 0;

  return GS_OK;
}

static int load_identity(const char* keyDirectory) {
  // Read again at every gs_init: each PC has its own folder.
  gs_identity_free(&identity);
  int ret = gs_identity_load(keyDirectory, &identity);
  if (ret != GS_OK) {
    gs_error = ret == GS_BAD_KEY ? "The pairing files of this PC cannot be read" : "Can't make the certificate of this Vita";
    return ret;
  }

  // The pairing sends the certificate file in hexadecimal. A larger, damaged
  // file (it takes 1.1 KB) stops at the size of cert_hex.
  size_t length = 0;
  for (const char *c = identity.cert_pem; *c && length + 3 <= sizeof(cert_hex); c++, length += 2)
    snprintf(cert_hex + length, 3, "%02x", (unsigned char)*c);
  cert_hex[length] = 0;
  return GS_OK;
}

static int load_serverinfo(PSERVER_DATA server, bool https) {
  uuid_t uuid;
  char uuid_str[UUID_STRLEN];
  char url[4096];
  int ret = GS_INVALID;
  char *pairedText = NULL;
  char *currentGameText = NULL;
  char *stateText = NULL;
  char *serverCodecModeSupportText = NULL;
  char *httpsPortText = NULL;
  char *macText = NULL;
  char *hostnameText = NULL;

  uuid_generate_random(uuid);
  uuid_unparse(uuid, uuid_str);

  snprintf(url, sizeof(url), "%s://%s:%d/serverinfo?uniqueid=%s&uuid=%s",
    https ? "https" : "http", server->serverInfo.address, https ? server->httpsPort : server->httpPort, unique_id, uuid_str);

  PHTTP_DATA data = http_create_data();
  if (data == NULL) {
    ret = GS_OUT_OF_MEMORY;
    goto cleanup;
  }
  if (http_request(url, data) != GS_OK) {
    ret = GS_IO_ERROR;
    goto cleanup;
  }

  if (xml_status(data->memory, data->size) == GS_ERROR) {
    ret = GS_ERROR;
    goto cleanup;
  }

  if (xml_search(data->memory, data->size, "currentgame", &currentGameText) != GS_OK) {
    goto cleanup;
  }

  // Read again at every status request (gs_update_status): the previous
  // strings go first.
  free((char *)server->serverInfo.serverInfoAppVersion);
  free((char *)server->serverInfo.serverInfoGfeVersion);
  free(server->gpuType);
  free(server->gsVersion);
  server->serverInfo.serverInfoAppVersion = NULL;
  server->serverInfo.serverInfoGfeVersion = NULL;
  server->gpuType = NULL;
  server->gsVersion = NULL;

  if (xml_search(data->memory, data->size, "PairStatus", &pairedText) != GS_OK)
    goto cleanup;

  if (xml_search(data->memory, data->size, "appversion", (char**) &server->serverInfo.serverInfoAppVersion) != GS_OK)
    goto cleanup;

  if (xml_search(data->memory, data->size, "state", &stateText) != GS_OK)
    goto cleanup;

  if (xml_search(data->memory, data->size, "ServerCodecModeSupport", &serverCodecModeSupportText) != GS_OK)
    goto cleanup;

  if (xml_search(data->memory, data->size, "gputype", &server->gpuType) != GS_OK)
    goto cleanup;

  if (xml_search(data->memory, data->size, "GsVersion", &server->gsVersion) != GS_OK)
    goto cleanup;

  if (xml_search(data->memory, data->size, "GfeVersion", (char**) &server->serverInfo.serverInfoGfeVersion) != GS_OK)
    goto cleanup;

  if (xml_search(data->memory, data->size, "HttpsPort", &httpsPortText) != GS_OK)
    goto cleanup;

  if (xml_search(data->memory, data->size, "mac", &macText) == GS_OK && macText != NULL) {
    TEXT_SET(server->mac, macText);
  } else {
    server->mac[0] = '\0';
  }
  server->hostname[0] = '\0';
  if (xml_search(data->memory, data->size, "hostname", &hostnameText) == GS_OK && hostnameText != NULL)
    TEXT_SET(server->hostname, hostnameText);

  xml_free_modelist(server->modes);   /* the list of the previous request */
  server->modes = NULL;
  if (xml_modelist(data->memory, data->size, &server->modes) != GS_OK)
    goto cleanup;

  // These fields are present on all version of GFE that this client supports
  if (!strlen(currentGameText) || !strlen(pairedText) || !strlen(server->serverInfo.serverInfoAppVersion) || !strlen(stateText))
    goto cleanup;

  server->paired = strcmp(pairedText, "1") == 0;
  server->currentGame = atoi(currentGameText);
  server->serverInfo.serverCodecModeSupport = atoi(serverCodecModeSupportText);
  server->serverMajorVersion = atoi(server->serverInfo.serverInfoAppVersion);
  server->isNvidiaSoftware = strstr(stateText, "MJOLNIR") != NULL;

  server->httpsPort = atoi(httpsPortText);
  if (!server->httpsPort)
    server->httpsPort = 47984;

  if (strstr(stateText, "_SERVER_BUSY") == NULL) {
    // After GFE 2.8, current game remains set even after streaming
    // has ended. We emulate the old behavior by forcing it to zero
    // if streaming is not active.
    server->currentGame = 0;
  }
  ret = GS_OK;

  cleanup:

  if (data != NULL)
    http_free_data(data);

  if (pairedText != NULL)
    free(pairedText);

  if (currentGameText != NULL)
    free(currentGameText);

  if (serverCodecModeSupportText != NULL)
    free(serverCodecModeSupportText);

  if (httpsPortText != NULL)
    free(httpsPortText);

  if (macText != NULL)
    free(macText);
  free(hostnameText);

  if (stateText != NULL)
    free(stateText);

  return ret;
}

int gs_update_status(PSERVER_DATA server) {
  return load_serverinfo(server, true);
}

static int load_server_status(PSERVER_DATA server) {
  int ret;
  int i;

  /* Fetch the HTTPS port if we don't have one yet */
  if (!server->httpsPort) {
    ret = load_serverinfo(server, false);
    if (ret != GS_OK)
      return ret;
  }

  // Modern GFE versions don't allow serverinfo to be fetched over HTTPS if the client
  // is not already paired. Since we can't pair without knowing the server version, we
  // make another request over HTTP if the HTTPS request fails. We can't just use HTTP
  // for everything because it doesn't accurately tell us if we're paired.
  ret = GS_INVALID;
  for (i = 0; i < 2 && ret != GS_OK; i++) {
    ret = load_serverinfo(server, i == 0);
  }

  if (ret == GS_OK && !server->unsupported) {
    if (server->serverMajorVersion > MAX_SUPPORTED_GFE_VERSION) {
      gs_error = "Ensure you're running the latest version of Moonlight Embedded or downgrade GeForce Experience and try again";
      ret = GS_UNSUPPORTED_VERSION;
    } else if (server->serverMajorVersion < MIN_SUPPORTED_GFE_VERSION) {
      gs_error = "Moonlight Embedded requires a newer version of GeForce Experience. Please upgrade GFE on your PC and try again.";
      ret = GS_UNSUPPORTED_VERSION;
    }
  }

  return ret;
}

static void bytes_to_hex(unsigned char *in, char *out, size_t len) {
  for (int i = 0; i < len; i++) {
    sprintf(out + i * 2, "%02x", in[i]);
  }
  out[len * 2] = 0;
}

static int sign_it(const char *msg, size_t mlen, unsigned char **sig, size_t *slen, EVP_PKEY *pkey) {
  int result = GS_FAILED;

  *sig = NULL;
  *slen = 0;

  EVP_MD_CTX *ctx = EVP_MD_CTX_create();
  if (ctx == NULL)
    return GS_FAILED;

  int rc = EVP_DigestSignInit(ctx, NULL, EVP_sha256(), NULL, pkey);
  if (rc != 1)
    goto cleanup;

  rc = EVP_DigestSignUpdate(ctx, msg, mlen);
  if (rc != 1)
    goto cleanup;

  size_t req = 0;
  rc = EVP_DigestSignFinal(ctx, NULL, &req);
  if (rc != 1 || !(req > 0))
    goto cleanup;

  *sig = OPENSSL_malloc(req);
  if (*sig == NULL)
    goto cleanup;

  *slen = req;
  rc = EVP_DigestSignFinal(ctx, *sig, slen);
  if (rc != 1 || req != *slen)
    goto cleanup;

  result = GS_OK;

  cleanup:
  EVP_MD_CTX_destroy(ctx);
  ctx = NULL;

  return result;
}

static bool verifySignature(const char *data, int dataLength, char *signature, int signatureLength, const char *cert) {
    X509* x509;
    BIO* bio = BIO_new(BIO_s_mem());
    BIO_puts(bio, cert);
    x509 = PEM_read_bio_X509(bio, NULL, NULL, NULL);

    BIO_free(bio);

    if (!x509) {
        return false;
    }

    EVP_PKEY* pubKey = X509_get_pubkey(x509);
    EVP_MD_CTX *mdctx = NULL;
    mdctx = EVP_MD_CTX_create();
    EVP_DigestVerifyInit(mdctx, NULL, EVP_sha256(), NULL, pubKey);
    EVP_DigestVerifyUpdate(mdctx, data, dataLength);
    int result = EVP_DigestVerifyFinal(mdctx, signature, signatureLength);

    X509_free(x509);
    EVP_PKEY_free(pubKey);
    EVP_MD_CTX_destroy(mdctx);

    return result > 0;
}

static void encrypt(const unsigned char *plaintext, int plaintextLen, const unsigned char *key, unsigned char *ciphertext) {
  EVP_CIPHER_CTX* cipher = EVP_CIPHER_CTX_new();

  EVP_EncryptInit(cipher, EVP_aes_128_ecb(), key, NULL);
  EVP_CIPHER_CTX_set_padding(cipher, 0);

  int ciphertextLen = 0;
  EVP_EncryptUpdate(cipher, ciphertext, &ciphertextLen, plaintext, plaintextLen);

  EVP_CIPHER_CTX_free(cipher);
}

static void decrypt(const unsigned char *ciphertext, int ciphertextLen, const unsigned char *key, unsigned char *plaintext) {
  EVP_CIPHER_CTX* cipher = EVP_CIPHER_CTX_new();

  EVP_DecryptInit(cipher, EVP_aes_128_ecb(), key, NULL);
  EVP_CIPHER_CTX_set_padding(cipher, 0);

  int plaintextLen = 0;
  EVP_DecryptUpdate(cipher, plaintext, &plaintextLen, ciphertext, ciphertextLen);

  EVP_CIPHER_CTX_free(cipher);
}

void gs_set_device_name(const char *name) {
  if (gs_url_encode(name, device_name, sizeof(device_name)) == 0)
    snprintf(device_name, sizeof(device_name), "%s", DEFAULT_DEVICE_NAME);
}

int gs_unpair(PSERVER_DATA server) {
  int ret = GS_OK;
  char url[4096];
  uuid_t uuid;
  char uuid_str[UUID_STRLEN];
  PHTTP_DATA data = http_create_data();
  if (data == NULL)
    return GS_OUT_OF_MEMORY;

  uuid_generate_random(uuid);
  uuid_unparse(uuid, uuid_str);
  snprintf(url, sizeof(url), "http://%s:%u/unpair?uniqueid=%s&uuid=%s", server->serverInfo.address, server->httpPort, unique_id, uuid_str);
  ret = http_request(url, data);

  http_free_data(data);
  return ret;
}

/* Sunshine (2026.914) drops a pairing request whose PIN was not typed after
 * 5 minutes and answers 408 (nvhttp.h, PAIRING_SESSION_TIMEOUT); the Vita gives
 * up 30 s later, so that this answer normally arrives first. The limit is for a
 * PC that went silent (asleep, Wi-Fi lost), which would otherwise be waited for
 * without end. */
#define PAIR_WAIT_S 330L

/* What the steps of a pairing share. */
typedef struct {
  PSERVER_DATA server;
  PHTTP_DATA data;             /* the PC's last answer */
  unsigned char aes_key[32];   /* made from the code (SHA-256 fits) */
  char pc_cert[8192];          /* the PC's certificate, PEM text */
  char challenge_answer[64];   /* what the PC answered to our challenge */
  char secret[16];             /* ours, revealed at the end */
} pairing;

/* One request of the pairing. The PC must answer "paired": 1. */
static int pair_step(pairing *p, bool https, const char *query, long timeout_s, bool (*cancel)(void)) {
  char url[5120], uuid_str[UUID_STRLEN];
  uuid_t uuid;
  uuid_generate_random(uuid);
  uuid_unparse(uuid, uuid_str);
  snprintf(url, sizeof(url), "%s://%s:%u/pair?uniqueid=%s&uuid=%s&devicename=%s&updateState=1&%s", https ? "https" : "http",
           p->server->serverInfo.address, https ? p->server->httpsPort : p->server->httpPort, unique_id, uuid_str, device_name,
           query);
  int ret = cancel ? http_request_cancelable(url, p->data, timeout_s, cancel) : http_request_timeout(url, p->data, timeout_s);
  if (ret != GS_OK || (ret = xml_status(p->data->memory, p->data->size)) != GS_OK)
    return ret;
  char *result = NULL;
  if ((ret = xml_search(p->data->memory, p->data->size, "paired", &result)) != GS_OK)
    return ret;
  if (strcmp(result, "1") != 0) {
    gs_error = "Pairing failed";
    ret = GS_FAILED;
  }
  free(result);
  return ret;
}

/* A field of the last answer, sent in hexadecimal; returns its length in bytes,
 * or a negative GS_ error. */
static int pair_field(pairing *p, char *name, char *out, size_t size, const char *too_big) {
  char *result = NULL;
  if (xml_search(p->data->memory, p->data->size, name, &result) != GS_OK)
    return GS_INVALID;
  int length = (int)(strlen(result) / 2);
  if (length > (int)size) {
    gs_error = too_big;
    length = GS_FAILED;
  }
  for (int i = 0; i < length; i++) {
    char hex_byte[3] = {result[i * 2], result[i * 2 + 1], '\0'};
    out[i] = (char)strtol(hex_byte, NULL, 16);
  }
  free(result);
  return length;
}

static int pair_hash_length(const pairing *p) {
  return p->server->serverMajorVersion >= 7 ? 32 : 20;
}

static void pair_hash(const pairing *p, const void *data, size_t length, unsigned char out[32]) {
  if (p->server->serverMajorVersion >= 7)
    SHA256(data, length, out);
  else
    SHA1(data, length, out);
}

/* The pairing rests on numbers nobody can guess: none is used when there are none. */
static bool random_bytes(unsigned char *out, int length) {
  if (RAND_bytes(out, length) == 1)
    return true;
  gs_error = "No random numbers";
  return false;
}

/* 1. This Vita's certificate for the PC's. The PC answers once the code has
 * been typed there; the user can give up. Both then make the same key of it. */
static int pair_certificates(pairing *p, const char *pin, bool (*cancel)(void)) {
  unsigned char salt_pin[16 + 4];
  char salt_hex[LEN_AS_HEX_STR(16)];
  if (!random_bytes(salt_pin, 16))
    return GS_FAILED;
  bytes_to_hex(salt_pin, salt_hex, 16);
  memcpy(salt_pin + 16, pin, 4);

  char query[sizeof(cert_hex) + 128];
  snprintf(query, sizeof(query), "phrase=getservercert&salt=%s&clientcert=%s", salt_hex, cert_hex);
  int ret = pair_step(p, false, query, PAIR_WAIT_S, cancel);
  if (ret != GS_OK)
    return ret;
  int length = pair_field(p, "plaincert", p->pc_cert, sizeof(p->pc_cert) - 1, "Server certificate too big");
  if (length < 0)
    return length;
  p->pc_cert[length] = 0;
  pair_hash(p, salt_pin, sizeof(salt_pin), p->aes_key);
  return GS_OK;
}

/* 2. A challenge that only the holder of the key can answer. */
static int pair_challenge(pairing *p) {
  unsigned char challenge[16], encrypted[sizeof(challenge)];
  char hex[SIZEOF_AS_HEX_STR(encrypted)], query[sizeof(hex) + 32];
  if (!random_bytes(challenge, sizeof(challenge)))
    return GS_FAILED;
  encrypt(challenge, sizeof(challenge), p->aes_key, encrypted);
  bytes_to_hex(encrypted, hex, sizeof(encrypted));
  snprintf(query, sizeof(query), "clientchallenge=%s", hex);
  int ret = pair_step(p, false, query, HTTP_REQUEST_TIMEOUT, NULL);
  if (ret != GS_OK)
    return ret;
  char answer[sizeof(p->challenge_answer)] = {0};
  int length = pair_field(p, "challengeresponse", answer, sizeof(answer), "Server challenge response too big");
  if (length < 0)
    return length;
  if (length < pair_hash_length(p) + 16) {
    gs_error = "Server challenge response too short";
    return GS_INVALID;
  }
  decrypt((unsigned char *)answer, sizeof(answer), p->aes_key, (unsigned char *)p->challenge_answer);
  return GS_OK;
}

/* 3. The answer to the PC's own challenge: a hash of it, of our certificate's
 * signature and of a secret. The PC answers with its secret, signed. */
static int pair_answer(pairing *p) {
  const ASN1_BIT_STRING *signature;
  X509_get0_signature(&signature, NULL, identity.cert);
  unsigned char all[16 + SIGNATURE_LEN + sizeof(p->secret)];
  if (signature->length > SIGNATURE_LEN) {
    gs_error = "Certificate signature too big";
    return GS_FAILED;
  }
  if (!random_bytes((unsigned char *)p->secret, sizeof(p->secret)))
    return GS_FAILED;
  memcpy(all, p->challenge_answer + pair_hash_length(p), 16);
  memcpy(all + 16, signature->data, signature->length);
  memcpy(all + 16 + signature->length, p->secret, sizeof(p->secret));

  unsigned char hash[32] = {0}, encrypted[sizeof(hash)];
  char hex[SIZEOF_AS_HEX_STR(encrypted)], query[sizeof(hex) + 32];
  pair_hash(p, all, 16 + signature->length + sizeof(p->secret), hash);
  encrypt(hash, sizeof(hash), p->aes_key, encrypted);
  bytes_to_hex(encrypted, hex, sizeof(encrypted));
  snprintf(query, sizeof(query), "serverchallengeresp=%s", hex);
  int ret = pair_step(p, false, query, HTTP_REQUEST_TIMEOUT, NULL);
  if (ret != GS_OK)
    return ret;

  char pc_secret[16 + SIGNATURE_LEN] = {0};
  int length = pair_field(p, "pairingsecret", pc_secret, sizeof(pc_secret), "Pairing secret too big");
  if (length < 0)
    return length;
  if (length != sizeof(pc_secret)) {
    gs_error = "Pairing secret of an unexpected size";
    return GS_INVALID;
  }
  if (!verifySignature(pc_secret, 16, pc_secret + 16, SIGNATURE_LEN, p->pc_cert)) {
    gs_error = "MITM attack detected";
    return GS_FAILED;
  }
  return GS_OK;
}

/* 4. Our secret, signed: the PC checks it against the answer of step 3. */
static int pair_reveal(pairing *p) {
  unsigned char *signature = NULL;
  size_t length = 0;
  if (sign_it(p->secret, sizeof(p->secret), &signature, &length, identity.key) != GS_OK || length != SIGNATURE_LEN) {
    OPENSSL_free(signature);
    gs_error = "Failed to sign data";
    return GS_FAILED;
  }
  unsigned char signed_secret[sizeof(p->secret) + SIGNATURE_LEN];
  char hex[SIZEOF_AS_HEX_STR(signed_secret)], query[sizeof(hex) + 32];
  memcpy(signed_secret, p->secret, sizeof(p->secret));
  memcpy(signed_secret + sizeof(p->secret), signature, SIGNATURE_LEN);
  OPENSSL_free(signature);
  bytes_to_hex(signed_secret, hex, sizeof(signed_secret));
  snprintf(query, sizeof(query), "clientpairingsecret=%s", hex);
  return pair_step(p, false, query, HTTP_REQUEST_TIMEOUT, NULL);
}

/* The PC says "paired" and gives its network address (for Wake-on-LAN) over
 * HTTPS only, sometimes a moment after the pairing. */
static void read_status_once_paired(PSERVER_DATA server) {
  for (int attempt = 0; attempt < 3; ++attempt) {
    if (load_serverinfo(server, true) == GS_OK && server->mac[0])
      return;
    sceKernelDelayThread(200 * 1000);
  }
}

int gs_pair(PSERVER_DATA server, char* pin, bool (*cancel)(void)) {
  gs_status_code = 0;
  if (server->paired) {
    gs_error = "Already paired";
    return GS_WRONG_STATE;
  }

  pairing p = {.server = server, .data = http_create_data()};
  if (p.data == NULL)
    return GS_OUT_OF_MEMORY;
  int ret = pair_certificates(&p, pin, cancel);
  if (ret == GS_OK)
    ret = pair_challenge(&p);
  if (ret == GS_OK)
    ret = pair_answer(&p);
  if (ret == GS_OK)
    ret = pair_reveal(&p);
  // 5. A last request over HTTPS: the PC accepts this Vita's certificate.
  if (ret == GS_OK)
    ret = pair_step(&p, true, "phrase=pairchallenge", HTTP_REQUEST_TIMEOUT, NULL);
  http_free_data(p.data);
  OPENSSL_cleanse(p.aes_key, sizeof(p.aes_key));
  OPENSSL_cleanse(p.secret, sizeof(p.secret));

  if (ret == GS_OK) {
    server->paired = true;
    read_status_once_paired(server);
    return GS_OK;
  }

  /* Sunshine has no /unpair (it answers 404): the reason of the failure would
   * be replaced by curl's "HTTP response code said error". */
  const char *reason = gs_error;
  int status = gs_status_code;
  gs_unpair(server);
  gs_error = reason;
  gs_status_code = status;

  // If we failed when attempting to pair with a game running, that's likely the issue.
  // Sunshine supports pairing with an active session, but GFE does not. Not when
  // the user gave up or the PC said why it refused.
  bool pc_said_why = gs_status_code != 0 && gs_status_code != 200;
  if (ret != GS_CANCELLED && !pc_said_why && server->currentGame != 0) {
    gs_error = "The computer is currently in a game. You must close the game before pairing.";
    ret = GS_WRONG_STATE;
  }
  return ret;
}

int gs_applist(PSERVER_DATA server, PAPP_LIST *list) {
  int ret = GS_OK;
  char url[4096];
  uuid_t uuid;
  char uuid_str[UUID_STRLEN];
  PHTTP_DATA data = http_create_data();
  if (data == NULL)
    return GS_OUT_OF_MEMORY;

  uuid_generate_random(uuid);
  uuid_unparse(uuid, uuid_str);
  snprintf(url, sizeof(url), "https://%s:%u/applist?uniqueid=%s&uuid=%s", server->serverInfo.address, server->httpsPort, unique_id, uuid_str);
  if (http_request(url, data) != GS_OK)
    ret = GS_IO_ERROR;
  else if (xml_status(data->memory, data->size) == GS_ERROR)
    ret = GS_ERROR;
  else if (xml_applist(data->memory, data->size, list) != GS_OK)
    ret = GS_INVALID;

  http_free_data(data);
  return ret;
}

/* Box art of one app (PNG bytes, as served by Sunshine's /appasset).
 * On success *png is malloc'd and owned by the caller. */
int gs_app_boxart(PSERVER_DATA server, int appId, char **png, size_t *size) {
  int ret = GS_OK;
  char url[4096];
  uuid_t uuid;
  char uuid_str[UUID_STRLEN];
  *png = NULL;
  *size = 0;
  PHTTP_DATA data = http_create_data();
  if (data == NULL)
    return GS_OUT_OF_MEMORY;

  uuid_generate_random(uuid);
  uuid_unparse(uuid, uuid_str);
  snprintf(url, sizeof(url), "https://%s:%u/appasset?uniqueid=%s&uuid=%s&appid=%d&AssetType=2&AssetIdx=0",
           server->serverInfo.address, server->httpsPort, unique_id, uuid_str, appId);
  if (http_request(url, data) != GS_OK) {
    ret = GS_IO_ERROR;
  } else if (data->size < 8 || memcmp(data->memory, "\x89PNG", 4) != 0) {
    ret = GS_INVALID;  /* not a PNG (error page or empty answer) */
  } else {
    *png = data->memory;
    *size = data->size;
    data->memory = NULL;
    data->size = 0;
  }
  http_free_data(data);
  return ret;
}

int gs_start_app(PSERVER_DATA server, STREAM_CONFIGURATION *config, int appId, bool sops, bool localaudio, int gamepad_mask) {
  int ret = GS_OK;
  uuid_t uuid;
  char* result = NULL;
  char uuid_str[UUID_STRLEN];

  PDISPLAY_MODE mode = server->modes;
  bool correct_mode = false;
  while (mode != NULL) {
    if (mode->width == config->width && mode->height == config->height) {
      if (mode->refresh == config->fps)
        correct_mode = true;
    }

    mode = mode->next;
  }

  if (!correct_mode && !server->unsupported)
    return GS_NOT_SUPPORTED_MODE;

  RAND_bytes(config->remoteInputAesKey, sizeof(config->remoteInputAesKey));
  memset(config->remoteInputAesIv, 0, sizeof(config->remoteInputAesIv));

  char url[4096];
  u_int32_t rikeyid = 0;
  RAND_bytes(config->remoteInputAesIv, sizeof(rikeyid));
  memcpy(&rikeyid, config->remoteInputAesIv, sizeof(rikeyid));
  rikeyid = htonl(rikeyid);
  char rikey_hex[SIZEOF_AS_HEX_STR(config->remoteInputAesKey)];
  bytes_to_hex(config->remoteInputAesKey, rikey_hex, sizeof(config->remoteInputAesKey));

  PHTTP_DATA data = http_create_data();
  if (data == NULL)
    return GS_OUT_OF_MEMORY;

  // Using an FPS value over 60 causes SOPS to default to 720p60,
  // so force it to 0 to ensure the correct resolution is set. We
  // used to use 60 here but that locked the frame rate to 60 FPS
  // on GFE 3.20.3.
  int fps = (server->isNvidiaSoftware && config->fps > 60) ? 0 : config->fps;

  uuid_generate_random(uuid);
  uuid_unparse(uuid, uuid_str);
  int surround_info = SURROUNDAUDIOINFO_FROM_AUDIO_CONFIGURATION(config->audioConfiguration);
  snprintf(url, sizeof(url), "https://%s:%u/%s?uniqueid=%s&uuid=%s&appid=%d&mode=%dx%dx%d&additionalStates=1&sops=%d&rikey=%s&rikeyid=%d&localAudioPlayMode=%d&surroundAudioInfo=%d&remoteControllersBitmap=%d&gcmap=%d%s%s",
           server->serverInfo.address, server->httpsPort, server->currentGame ? "resume" : "launch", unique_id, uuid_str, appId, config->width, config->height, fps, sops, rikey_hex, rikeyid, localaudio, surround_info, gamepad_mask, gamepad_mask,
           (config->supportedVideoFormats & VIDEO_FORMAT_MASK_10BIT) ? "&hdrMode=1&clientHdrCapVersion=0&clientHdrCapSupportedFlagsInUint32=0&clientHdrCapMetaDataId=NV_STATIC_METADATA_TYPE_1&clientHdrCapDisplayData=0x0x0x0x0x0x0x0x0x0x0" : "",
           LiGetLaunchUrlQueryParameters());
  // The PC starts the game before it answers, which can take a while (120 s as moonlight-qt).
  if ((ret = http_request_timeout(url, data, 120)) != GS_OK)
    goto cleanup;

  if (((ret = xml_status(data->memory, data->size)) != GS_OK))
    goto cleanup;
  else if ((ret = xml_search(data->memory, data->size, "gamesession", &result)) != GS_OK &&
           (ret = xml_search(data->memory, data->size, "resume", &result)) != GS_OK)
    goto cleanup;

  if (!strcmp(result, "0")) {
    ret = GS_FAILED;
    goto cleanup;
  }
  // Only now: Sunshine refuses inside an HTTP 200 answer (status 400 "An app is
  // already running", 503 "No running app to resume"), and the game the Vita
  // believed running decides between launch and resume next time.
  server->currentGame = appId;

  free(result);
  result = NULL;

  if (xml_search(data->memory, data->size, "sessionUrl0", &result) == GS_OK) {
    free((char *)server->serverInfo.rtspSessionUrl);   /* the previous stream's */
    server->serverInfo.rtspSessionUrl = result;
    result = NULL;
  }

  cleanup:
  if (result != NULL)
    free(result);

  http_free_data(data);
  return ret;
}

int gs_quit_app(PSERVER_DATA server) {
  int ret = GS_OK;
  char url[4096];
  uuid_t uuid;
  char uuid_str[UUID_STRLEN];
  char* result = NULL;
  PHTTP_DATA data = http_create_data();
  if (data == NULL)
    return GS_OUT_OF_MEMORY;

  uuid_generate_random(uuid);
  uuid_unparse(uuid, uuid_str);
  snprintf(url, sizeof(url), "https://%s:%u/cancel?uniqueid=%s&uuid=%s", server->serverInfo.address, server->httpsPort, unique_id, uuid_str);
  if ((ret = http_request_timeout(url, data, 30)) != GS_OK)
    goto cleanup;

  if (((ret = xml_status(data->memory, data->size)) != GS_OK))
    goto cleanup;
  else if ((ret = xml_search(data->memory, data->size, "cancel", &result)) != GS_OK)
    goto cleanup;

  if (strcmp(result, "0") == 0) {
    ret = GS_FAILED;
    goto cleanup;
  }

  cleanup:
  if (result != NULL)
    free(result);

  http_free_data(data);
  return ret;
}

static unsigned opened = 0;

unsigned gs_opened(void) {
  return opened;
}

void gs_move_server(PSERVER_DATA to, PSERVER_DATA from) {
  free((char *)to->serverInfo.serverInfoAppVersion);
  free((char *)to->serverInfo.serverInfoGfeVersion);
  free((char *)to->serverInfo.rtspSessionUrl);
  free(to->gpuType);
  free(to->gsVersion);
  xml_free_modelist(to->modes);
  *to = *from;
  memset(from, 0, sizeof(*from));
}

int gs_init(PSERVER_DATA server, char *address, unsigned short httpPort, const char *keyDirectory, int log_level, bool unsupported) {
  mkdirtree(keyDirectory);
  if (load_unique_id(keyDirectory) != GS_OK)
    return GS_FAILED;

  int ret = load_identity(keyDirectory);
  if (ret != GS_OK)
    return ret;

  http_init(identity.cert_pem, identity.key_pem, log_level);
  opened++;

  // The strings of the PC opened before (read by libgamestream, so its own)
  free((char *)server->serverInfo.serverInfoAppVersion);
  free((char *)server->serverInfo.serverInfoGfeVersion);
  free((char *)server->serverInfo.rtspSessionUrl);
  LiInitializeServerInformation(&server->serverInfo);
  server->serverInfo.address = address;
  server->unsupported = unsupported;
  server->httpPort = httpPort ? httpPort : 47989;
  server->httpsPort = 0; /* Populated by load_server_status() */
  return load_server_status(server);
}

int gs_get_server_mac(PSERVER_DATA server, char *mac, unsigned int size) {
  if (!server || !mac || size == 0) return GS_INVALID;
  if (!server->mac[0]) {
    // try to update server info if possible
    if (load_serverinfo(server, true) != GS_OK) {
      return GS_INVALID;
    }
  }
  if (!server->mac[0])
    return GS_INVALID;
  text_copy(mac, size, server->mac);
  return GS_OK;
}
