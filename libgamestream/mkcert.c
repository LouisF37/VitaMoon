/*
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

#include "mkcert.h"

#include <openssl/asn1.h>
#include <openssl/bn.h>
#include <openssl/evp.h>
#include <openssl/rsa.h>
#include <openssl/x509.h>

#define KEY_BITS 2048
#define VALID_SECONDS (60L * 60 * 24 * 365 * 10)

static EVP_PKEY *make_key(void) {
  EVP_PKEY *key = NULL;
  EVP_PKEY_CTX *ctx = EVP_PKEY_CTX_new_id(EVP_PKEY_RSA, NULL);
  if (ctx == NULL)
    return NULL;
  if (EVP_PKEY_keygen_init(ctx) <= 0 || EVP_PKEY_CTX_set_rsa_keygen_bits(ctx, KEY_BITS) <= 0 ||
      EVP_PKEY_keygen(ctx, &key) <= 0)
    key = NULL;
  EVP_PKEY_CTX_free(ctx);
  return key;
}

bool mkcert_generate(X509 **cert_out, EVP_PKEY **key_out) {
  EVP_PKEY *key = make_key();
  X509 *cert = X509_new();
  // The name GameStream clients use: the PC knows them by the key, not by it.
  static const unsigned char k_name[] = "NVIDIA GameStream Client";
  bool ok = key != NULL && cert != NULL && X509_set_version(cert, 2) &&
            ASN1_INTEGER_set(X509_get_serialNumber(cert), 0) &&
            X509_gmtime_adj(X509_getm_notBefore(cert), 0) != NULL &&
            X509_gmtime_adj(X509_getm_notAfter(cert), VALID_SECONDS) != NULL && X509_set_pubkey(cert, key) &&
            X509_NAME_add_entry_by_txt(X509_get_subject_name(cert), "CN", MBSTRING_ASC, k_name, -1, -1, 0) &&
            X509_set_issuer_name(cert, X509_get_subject_name(cert)) && X509_sign(cert, key, EVP_sha256()) > 0;
  if (!ok) {
    X509_free(cert);
    EVP_PKEY_free(key);
    return false;
  }
  *cert_out = cert;
  *key_out = key;
  return true;
}
