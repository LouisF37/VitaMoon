/*
 * This file is part of VitaMoon (GPL-3.0, see LICENSE).
 *
 * The certificate and private key by which a PC knows this Vita once paired,
 * one pair per PC, in the PC's folder (client.pem, key.pem).
 *
 * Whoever holds the key can control the PC as the Vita does: the folder is not
 * to be given to anyone. 2.0.0-beta.1 to rc.1 encrypted it on the card, which
 * earlier versions cannot read; since rc.2 it is in clear again, as in 1.x.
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

/* Reads the pair of a folder; makes one when there is no certificate, which is
 * a PC never paired. A pair that is there is never replaced: when it cannot be
 * read, GS_BAD_KEY, and its files stay as they are. GS_FAILED when a new pair
 * could not be made. A key encrypted by 2.0.0-beta.1 to rc.1 is written in
 * clear again; one in clear is only read. */
int gs_identity_load(const char *folder, gs_identity *out);

void gs_identity_free(gs_identity *identity);
