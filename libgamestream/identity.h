/*
 * This file is part of VitaMoon (GPL-3.0, see LICENSE).
 *
 * The certificate and private key by which a PC knows this Vita once paired,
 * one pair per PC, in the PC's folder (client.pem, key.pem).
 *
 * Whoever holds the key can control the PC as the Vita does, so it is written
 * encrypted (since 2.0) with a passphrase made from this console's identifier:
 * a memory card or a backup read elsewhere does not give it away. A program
 * running on this Vita could still work the passphrase out.
 */
#pragma once

#include <openssl/evp.h>
#include <openssl/x509.h>

typedef struct {
  X509 *cert;
  EVP_PKEY *key;
  char *cert_pem;   /* both as PEM text, the key in clear, for the HTTPS requests */
  char *key_pem;
} gs_identity;

/* Reads the pair of a folder. A key in clear (VitaMoon 1.x) is written again,
 * encrypted. A pair that is missing, damaged or made on another Vita is made
 * anew: the PC then asks for a pairing. GS_OK or GS_FAILED. */
int gs_identity_load(const char *folder, gs_identity *out);

void gs_identity_free(gs_identity *identity);
