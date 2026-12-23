// Copyright (C) 2017 Markus Wanner <markus@bluegap.ch>
//
// This program is made available under the GNU GPL version 2.0 or
// greater. See the accompanying file COPYING for details.
//
// This program is distributed WITHOUT ANY WARRANTY; without even the
// implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR
// PURPOSE.

#ifndef __BOTAN_GLUE_H__
#define __BOTAN_GLUE_H__

// This header file represents a very tiny wrapper around Botan to abstract
// a bit from the various versions monotone supports.  It certainly
// deduplicates some of the version checks.  All compilation units that
// would otherwise require at least one BOTAN_VERSION_CODE condition should
// instead include this header, so the conditional code is centralized.

#include <memory>
#include <stdexcept>

#include <botan/version.h>

#include <botan/data_src.h>
#include <botan/mem_ops.h>

#include <botan/filters.h>
#include <botan/pubkey.h>


#if defined(BOTAN_HAS_ZLIB)
  #include <botan/filter.h>
#else
  // use the custom gzip code otherwise
#endif


// Botan 2.0 and newer expect the cipher first, followed by the digest. The
// name of the latter must match the one Botan uses for the OID of its HMAC,
// which changed from SHA-160 to SHA-1 with Botan 3.
#if BOTAN_VERSION_CODE >= BOTAN_VERSION_CODE_FOR(3,0,0)
const static char * PBE_PKCS5_KEY_FORMAT =
  "PBE-PKCS5v20(TripleDES/CBC,SHA-1)";
#else
const static char * PBE_PKCS5_KEY_FORMAT =
  "PBE-PKCS5v20(TripleDES/CBC,SHA-160)";
#endif


typedef Botan::secure_vector<Botan::byte> secure_byte_vector;

extern void initialize_botan(bool for_testing = false);

// Botan version agnostic helper functions for loading a private key.
class Passphrase_Required : public std::runtime_error
  { using std::runtime_error::runtime_error; };

#if BOTAN_VERSION_CODE >= BOTAN_VERSION_CODE_FOR(3,0,0)
using PrivateKeyPtr = std::shared_ptr<Botan::Private_Key>;
#else
using PrivateKeyPtr = std::shared_ptr<Botan::PKCS8_PrivateKey>;
#endif

extern PrivateKeyPtr load_pkcs8_key(std::string const & name, std::string const & kp);

#endif   // __BOTAN_GLUE_H__
