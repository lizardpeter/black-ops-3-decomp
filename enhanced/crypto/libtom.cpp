// The game's and DemonWare's cryptography, enhanced (P0099, B0149): libtomcrypt 1.18.2 and libtommath 1.3.0 instead of
// the exe's 1.10 and 0.39.
//
// It checks the signatures of the fastfiles, of DemonWare's replies and of the publisher's files, decrypts fastfiles, and
// lets two players agree on a session's secret. These are all the functions the game calls that use a key, a hash or a
// number; they pass keys, states and errors to each other, so they are replaced together. What stays the exe's is the
// tables of ciphers, hashes and random generators with the functions that fill and search them: a number the game got
// from one is turned into the current library's by the name in the table.
//
// Every result is the same as the original's in form and value: a player with this meets one without. rsa_verify_hash is
// in enhanced/libs/DemonWareGDK/external/libtomcrypt (P0056).
#include <stddef.h>

template <int Size>
struct Descriptor
{
	const char *name;
	char rest[Size - 8];
};
extern Descriptor<0x98> cipher_descriptor[32];  // 1435A7520
extern Descriptor<0x80> hash_descriptor[32];    // 1435A8820

static const char *CipherName(int index)
{
	return index < 0 || index >= 32 ? nullptr : cipher_descriptor[index].name;
}

const char *CryptHashName(int index)
{
	return index < 0 || index >= 32 ? nullptr : hash_descriptor[index].name;
}

struct EccKey;
struct rsa_key;
typedef unsigned char Byte;
typedef unsigned long Size;

extern "C" {

// external/config/libtomcrypt-1.18.2/libtom_t7.c
int t7_hash_memory(const char *hash, const Byte *in, Size size, Byte *out, Size *outSize);
int t7_hmac_init(void *hmac, const char *hash, const Byte *key, Size size);
int t7_ctr_start(const char *cipher, const Byte *iv, const Byte *key, int size, int rounds, int mode, void *ctr);
int t7_rsa_import(const Byte *in, Size size, rsa_key *key);
void t7_rsa_free(rsa_key *key);
int t7_rsa_encrypt_key(const Byte *in, Size size, Byte *out, Size *outSize, const Byte *label, Size labelSize, const char *hash, rsa_key *key);
int t7_ecc_make_key(int size, EccKey *key);
int t7_ecc_export(Byte *out, Size *size, int type, const EccKey *key);
int t7_ecc_import(const Byte *in, Size size, EccKey *key);
void t7_ecc_free(const EccKey *key);
int t7_ecc_shared_secret(const EccKey *own, const EccKey *theirs, Byte *out, Size *size);
int t7_ecc_verify_hash(const Byte *sig, Size sigSize, const Byte *hash, Size hashSize, int *stat, const EccKey *key);

// the library's own, on states the same as the exe's or only ever passed on
int ltc1182_md5_init(void *state);
int ltc1182_md5_process(void *state, const Byte *in, Size size);
int ltc1182_md5_done(void *state, Byte *out);
int ltc1182_sha1_init(void *state);
int ltc1182_sha1_process(void *state, const Byte *in, Size size);
int ltc1182_sha1_done(void *state, Byte *out);
int ltc1182_hmac_process(void *hmac, const Byte *in, Size size);
int ltc1182_hmac_done(void *hmac, Byte *out, Size *size);
int ltc1182_ctr_encrypt(const Byte *in, Byte *out, Size size, void *ctr);
const char *ltc1182_error_to_string(int error);

// ---- hashes ----

int md5_init(void *state) { return ltc1182_md5_init(state); }  // 1429F7C50
int md5_process(void *state, const Byte *in, Size size) { return ltc1182_md5_process(state, in, size); }  // 1429F7C80
int md5_done(void *state, Byte *out) { return ltc1182_md5_done(state, out); }  // 1429F7D60
int sha1_init(void *state) { return ltc1182_sha1_init(state); }  // 1429F8F20
int sha1_process(void *state, const Byte *in, Size size) { return ltc1182_sha1_process(state, in, size); }  // 1429F8F50
int sha1_done(void *state, Byte *out) { return ltc1182_sha1_done(state, out); }  // 1429F9030

// 1429F99A0
int hash_memory(int hash, const Byte *in, Size size, Byte *out, Size *outSize)
{
	return t7_hash_memory(CryptHashName(hash), in, size, out, outSize);
}

// 1429F8B10
int hmac_init(void *hmac, int hash, const Byte *key, Size size)
{
	return t7_hmac_init(hmac, CryptHashName(hash), key, size);
}

int hmac_process(void *hmac, const Byte *in, Size size) { return ltc1182_hmac_process(hmac, in, size); }  // 1429F8A60
int hmac_done(void *hmac, Byte *out, Size *size) { return ltc1182_hmac_done(hmac, out, size); }  // 1429F8CB0

// ---- AES-CTR ----

// 1429F3540
int ctr_start(int cipher, const Byte *iv, const Byte *key, int size, int rounds, int mode, void *ctr)
{
	return t7_ctr_start(CipherName(cipher), iv, key, size, rounds, mode, ctr);
}

int ctr_encrypt(const Byte *in, Byte *out, Size size, void *ctr) { return ltc1182_ctr_encrypt(in, out, size, ctr); }  // 1429FCCF0

// ---- RSA ----

int rsa_import(const Byte *in, Size size, rsa_key *key) { return t7_rsa_import(in, size, key); }  // 1429F5CA0
void rsa_free(rsa_key *key) { t7_rsa_free(key); }  // 1429F6110

// 1429F8940. The padding draws from the system's generator, as the exe's "sprng" does.
int rsa_encrypt_key(const Byte *in, Size size, Byte *out, Size *outSize, const Byte *label, Size labelSize, void *, int, int hash, rsa_key *key)
{
	return t7_rsa_encrypt_key(in, size, out, outSize, label, labelSize, CryptHashName(hash), key);
}

// ---- elliptic curves ----

// DemonWare starts a generator of its own (Yarrow) with 128 bytes of the system's, only to make one key. ecc_make_key uses the
// system's directly, so there is nothing for these to do.
int yarrow_start(void *) { return 0; }  // 142D1E5F0
int yarrow_add_entropy(const Byte *, Size, void *) { return 0; }  // 142D1E650
int yarrow_ready(void *) { return 0; }  // 142D1E730

int ecc_make_key(void *, int, int size, EccKey *key) { return t7_ecc_make_key(size, key); }  // 142D1E8F0
int ecc_export(Byte *out, Size *size, int type, EccKey *key) { return t7_ecc_export(out, size, type, key); }  // 142D1EB80
int ecc_import(const Byte *in, Size size, EccKey *key) { return t7_ecc_import(in, size, key); }  // 1429F9A80
void ecc_free(EccKey *key) { t7_ecc_free(key); }  // 142D1EB50

// 142D1ED20
int ecc_shared_secret(EccKey *own, EccKey *theirs, Byte *out, Size *size)
{
	return t7_ecc_shared_secret(own, theirs, out, size);
}

// 1429FA850
int ecc_verify_hash(const Byte *sig, Size sigSize, const Byte *hash, Size hashSize, int *stat, EccKey *key)
{
	return t7_ecc_verify_hash(sig, sigSize, hash, hashSize, stat, key);
}

const char *error_to_string(int error) { return ltc1182_error_to_string(error); }  // 142D1E8D0
}
