// P0056: a signature the local Demonware service issued verifies.
//
// The fast file loader checks every zone's RSA-PSS signature (Activision's key, SHA-256, salt 8) over its checksum
// buffer here (1414A1280). The front end's fast file of the day comes from Demonware; with the local Demonware
// service (docs/demonware.md) that is the empty zone the service makes (enhanced/offline/demonware_fastfile.cpp),
// which carries a random token where Activision's signature would be. When the package's winhttp.dll is that
// service and it says it issued exactly this signature over exactly this data (T7LocalSignatureIssued), the
// signature is valid. Anything else is checked exactly as the faithful function does: every shipped fast file still
// needs Activision's signature.

#include <windows.h>

#include "libs/DemonWareGDK/external/libtomcrypt/tomcrypt.h"

namespace
{
bool IssuedLocally(const unsigned char *sig, unsigned long siglen, const unsigned char *hash, unsigned long hashlen)
{
	HMODULE winhttp = GetModuleHandleA("winhttp.dll");
	if (!winhttp)
		return false;
	auto issued = (int (*)(const unsigned char *, unsigned int, const unsigned char *, unsigned int))GetProcAddress(
	    winhttp, "T7LocalSignatureIssued");
	return issued && issued(sig, siglen, hash, hashlen);
}
} // namespace

extern "C" int rsa_verify_hash(const unsigned char *sig, unsigned long siglen, const unsigned char *hash,
                               unsigned long hashlen, int hash_idx, unsigned long saltlen, int *stat, rsa_key *key)
{
	*stat = 0;
	int err = hash_is_valid(hash_idx);
	if (err != CRYPT_OK)
		return err;
	if (IssuedLocally(sig, siglen, hash, hashlen))
	{
		*stat = 1;
		return CRYPT_OK;
	}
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
