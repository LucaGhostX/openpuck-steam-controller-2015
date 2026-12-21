#include "ps4_auth_crypto.h"
#ifdef PORT_PS4_LOG
#include <Arduino.h>
#include <OpenPuckMbedTLS.h>
#include <mbedtls/rsa.h>
#include <mbedtls/sha256.h>
#include <mbedtls/hmac_drbg.h>
#include <mbedtls/version.h>

// RSA import/completion and signing/export sequence adapted from GP2040-CE,
// src/drivers/ps4/PS4Auth.cpp (MIT, see LICENSE-GP2040-CE.txt and NOTICE.md).
// Copyright (c) 2024 OpenStickCommunity (gp2040-ce.info)
// Copyright (c) 2021 Jason Skuby (mytechtoybox.com)
// OpenPuck adaptations: local PKCS#8 storage, validated input, hardware-seeded
// DRBG, and independent worker ownership. No credentials in this source.
#if MBEDTLS_VERSION_NUMBER != 0x03060500
#error "Use the pinned OpenPuck Mbed TLS 3.6.5 dependency"
#endif

namespace ps4auth {
namespace {
mbedtls_rsa_context rsa;
uint8_t serial[16], certificate[256];
bool validKey;
}

bool cryptoBegin(const uint8_t *data, size_t size)
{
	if (!data || !ps4cred::valid(data, size))
		return false;
	PrivateParts parts{};
	if (!privateParts(data + ps4cred::prefix, ps4cred::le32(data + 4),
			  parts))
		return false;

	mbedtls_rsa_init(&rsa);
	mbedtls_rsa_set_padding(&rsa, MBEDTLS_RSA_PKCS_V21,
				MBEDTLS_MD_SHA256);
	const int imported = mbedtls_rsa_import_raw(
		&rsa, parts.n.p, parts.n.n, parts.p.p, parts.p.n,
		parts.q.p, parts.q.n, nullptr, 0, parts.e.p, parts.e.n);
	validKey = imported == 0 && mbedtls_rsa_complete(&rsa) == 0 &&
		   mbedtls_rsa_get_len(&rsa) == 256 &&
		   mbedtls_rsa_check_privkey(&rsa) == 0;
	if (!validKey) {
		mbedtls_rsa_free(&rsa);
		return false;
	}
	memcpy(serial, data + 8, sizeof serial);
	memcpy(certificate, data + 24, sizeof certificate);
	return true;
}

bool cryptoSign(const Job &job, uint8_t *reply)
{
	if (!validKey || !reply)
		return false;
	// Unlike the upstream fixed-seed rand() callback, the DRBG fills every
	// requested byte and is seeded anew for each operation.
	uint32_t entropy[16];
	for (auto &word : entropy)
		word = rp2040.hwrand32();
	mbedtls_hmac_drbg_context rng;
	mbedtls_hmac_drbg_init(&rng);
	const auto *md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
	const int seeded = md ? mbedtls_hmac_drbg_seed_buf(
					&rng, md,
					reinterpret_cast<uint8_t *>(entropy),
					sizeof entropy) : -1;
	ps4cred::wipe(entropy, sizeof entropy);
	uint8_t digest[32]{};
	bool ok = seeded == 0 &&
		  mbedtls_sha256(job.nonce, sizeof job.nonce, digest, 0) == 0;
	if (ok)
		ok = mbedtls_rsa_rsassa_pss_sign(
			     &rsa, mbedtls_hmac_drbg_random, &rng,
			     MBEDTLS_MD_SHA256, sizeof digest, digest, reply) == 0;
	mbedtls_hmac_drbg_free(&rng);
	ps4cred::wipe(digest, sizeof digest);
	if (ok) {
		memcpy(reply + 256, serial, sizeof serial);
		ok = mbedtls_rsa_export_raw(&rsa, reply + 272, 256,
					    nullptr, 0, nullptr, 0, nullptr, 0,
					    reply + 528, 256) == 0;
	}
	if (ok) {
		memcpy(reply + 784, certificate, sizeof certificate);
		memset(reply + 1040, 0, 24);
	} else {
		ps4cred::wipe(reply, responseSize);
	}
	return ok;
}
}
#endif
