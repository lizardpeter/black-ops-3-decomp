// Demonware's RSA public key (LibTomMath / LibTomCrypt). Names are the library's own log strings
// ("bdRSAKey::verifySignatureSHA256", __FILE__ ...\bdCore\bdCrypto\bdRSAKey.cpp); the layout is only what the
// reconstructed methods use and the prototype is this reconstruction's: verifySignatureSHA256(signature, data, size)
// hashes data with SHA-256 and checks a signature of the key's size (this + 0x50) against it.
#pragma once

class bdRSAKey
{
public:
	bool verifySignatureSHA256(const unsigned char *signature, const unsigned char *data, unsigned int dataSize);

	unsigned char m_unknown0[0x50];
	int m_keySize; // 0x50, bytes: 0x80 to 0x200
};
