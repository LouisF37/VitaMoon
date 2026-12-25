/*
 * Created by Diego Waxemberg on 10/16/14.
 * Copyright (c) 2014 Limelight Stream. All rights reserved.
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

#pragma once

#include <stdbool.h>
#include <openssl/evp.h>
#include <openssl/x509.h>

/* A new RSA key and its self-signed certificate; the caller frees both. */
bool mkcert_generate(X509 **cert, EVP_PKEY **key);
