// libs/DemonWareGDK/external/libtomcrypt/src/pk/rsa/rsa_verify_hash.c
//
// Demonware's libtomcrypt (the PS4 beta's DWARF places it at libs/DemonWare/external/libtomcrypt/...). The Store
// build's rsa_verify_hash is the beta's: the older API with no padding argument, so always PKCS #1 v2.1 PSS. It
// checks Activision's fast file signatures (the loader, 1414A1280) and Demonware's.

#include "libs/DemonWareGDK/external/libtomcrypt/tomcrypt.h"

// 1429F6160  libs/DemonWareGDK/external/libtomcrypt/src/pk/rsa/rsa_verify_hash.c
extern "C" int rsa_verify_hash(const unsigned char *sig, unsigned long siglen, const unsigned char *hash,
                               unsigned long hashlen, int hash_idx, unsigned long saltlen, int *stat, rsa_key *key)
{
	*stat = 0;
	int err = hash_is_valid(hash_idx);
	if (err != CRYPT_OK)
		return err;
	int modulus_bitlen = ltc_mp.count_bits(key->N);
	if ((int)ltc_mp.unsigned_size(key->N) != (int)siglen)
		return CRYPT_INVALID_PACKET;
	unsigned char *tmpbuf = (unsigned char *)libTomCryptMalloc(siglen);
	if (tmpbuf == nullptr)
		return CRYPT_MEM;
	unsigned long x = siglen;
	err = ltc_mp.rsa_me(sig, siglen, tmpbuf, &x, PK_PUBLIC, key);
	if (err == CRYPT_OK)
		err = pkcs_1_pss_decode(hash, hashlen, tmpbuf, x, saltlen, hash_idx, modulus_bitlen, stat);
	libTomCryptFree(tmpbuf);
	return err;
}
