/* What enhanced/crypto/libtom.cpp calls: libtomcrypt 1.18.2's functions, set up to run on libtommath 1.3.0 and the
   system's random numbers, on the structures the game has room for. This repo's own. */
#include <tomcrypt.h>
#include <stddef.h>
#include <string.h>

int s_mp_rand_platform(void *out, size_t size); /* random.c: 0 when it worked */

/* What the game keeps on its stack for 1.10's. The hashes' are the same in both, and so are the rsa_key and the numbers in
   it (random.c): DemonWare (142D0C800) has the exe's own libtommath count an RSA key's bits. */
_Static_assert(offsetof(hash_state, sha1.state) == 8 && offsetof(hash_state, sha1.curlen) == 28 && offsetof(hash_state, sha1.buf) == 32 &&
               offsetof(hash_state, md5.state) == 8 && offsetof(hash_state, md5.curlen) == 24 && offsetof(hash_state, md5.buf) == 28 &&
               sizeof(hash_state) <= 0xD0, "hash states");
_Static_assert(sizeof(symmetric_CTR) <= 1040, "DB_DecompressIOStream");
_Static_assert(sizeof(hmac_state) <= 0x1B0, "141FA6A20");
_Static_assert(sizeof(rsa_key) == 72 && offsetof(rsa_key, N) == 24, "rsa_key");

enum { SHA1, SHA256, MD5, TIGER };

static unsigned long SystemRandom(unsigned char *out, unsigned long size, prng_state *state)
{
	return s_mp_rand_platform(out, size) == 0 ? size : 0;
}

static int SystemReady(prng_state *state) { return CRYPT_OK; }

/* Each call sets up what it needs, always to the same values: the game calls from several threads. */
static void SetUp(void)
{
	ltc_mp = ltm_desc;
	hash_descriptor[SHA1] = sha1_desc;
	hash_descriptor[SHA256] = sha256_desc;
	hash_descriptor[MD5] = md5_desc;
	hash_descriptor[TIGER] = tiger_desc;
	cipher_descriptor[0] = aes_desc;
	prng_descriptor[0].name = "system";
	prng_descriptor[0].ready = SystemReady;
	prng_descriptor[0].read = SystemRandom;
}

/* the hash of that name, -1 for none */
static int Hash(const char *name)
{
	int i;
	for (i = SHA1; i <= TIGER; ++i)
		if (name && !strcmp(hash_descriptor[i].name, name))
			return i;
	return -1;
}

/* ---- hashes ---- */

int t7_hash_memory(const char *hash, const unsigned char *in, unsigned long size, unsigned char *out, unsigned long *outSize)
{
	SetUp();
	return hash_memory(Hash(hash), in, size, out, outSize);
}

int t7_hmac_init(hmac_state *hmac, const char *hash, const unsigned char *key, unsigned long size)
{
	SetUp();
	return hmac_init(hmac, Hash(hash), key, size);
}

/* ---- AES-CTR: the fastfiles ---- */

int t7_ctr_start(const char *cipher, const unsigned char *iv, const unsigned char *key, int size, int rounds, int mode, symmetric_CTR *ctr)
{
	SetUp();
	if (!cipher || strcmp(cipher, aes_desc.name))
		return CRYPT_INVALID_CIPHER;
	return ctr_start(0, iv, key, size, rounds, mode ? CTR_COUNTER_BIG_ENDIAN : CTR_COUNTER_LITTLE_ENDIAN, ctr);
}

/* ---- RSA ---- */

/* ltm_desc names it; nothing here makes an RSA key */
int rsa_make_key(prng_state *prng, int index, int size, long e, rsa_key *key)
{
	return CRYPT_INVALID_ARG;
}

int t7_rsa_import(const unsigned char *in, unsigned long size, rsa_key *key)
{
	SetUp();
	return rsa_import(in, size, key);
}

void t7_rsa_free(rsa_key *key)
{
	SetUp();
	rsa_free(key);
}

int t7_rsa_verify_hash(const unsigned char *sig, unsigned long sigSize, const unsigned char *hash, unsigned long hashSize, const char *kind,
                       unsigned long saltSize, int *stat, rsa_key *key)
{
	SetUp();
	return rsa_verify_hash_ex(sig, sigSize, hash, hashSize, LTC_PKCS_1_PSS, Hash(kind), saltSize, stat, key);
}

int t7_rsa_encrypt_key(const unsigned char *in, unsigned long size, unsigned char *out, unsigned long *outSize, const unsigned char *label,
                       unsigned long labelSize, const char *hash, rsa_key *key)
{
	SetUp();
	return rsa_encrypt_key_ex(in, size, out, outSize, label, labelSize, 0, 0, Hash(hash), LTC_PKCS_1_OAEP, key);
}

/* ---- elliptic curves ---- */

/* The game's key, as its older library has it: no pointer to the curve's numbers, which `index` tells. bdECCKey has room
   for this and no more. Every call works on the library's own ecc_key, made from it. */
typedef struct GameEccKey
{
	int type, index;
	void *x, *y, *z, *k;
} GameEccKey;
_Static_assert(sizeof(GameEccKey) == 0x28, "bdECCKey holds one");

static void Take(const GameEccKey *from, ecc_key *key)
{
	int curves = 0;
	while (ltc_ecc_sets[curves].size)
		++curves;
	key->type = from->type;
	key->idx = from->index;
	key->dp = from->index >= 0 && from->index < curves ? &ltc_ecc_sets[from->index] : &ltc_ecc_sets[curves];
	key->pubkey.x = from->x;
	key->pubkey.y = from->y;
	key->pubkey.z = from->z;
	key->k = from->k;
}

static void Give(const ecc_key *key, GameEccKey *to)
{
	to->type = key->type;
	to->index = (int)(key->dp - ltc_ecc_sets); /* a key it makes has -1 here */
	to->x = key->pubkey.x;
	to->y = key->pubkey.y;
	to->z = key->pubkey.z;
	to->k = key->k;
}

int t7_ecc_make_key(int size, GameEccKey *to)
{
	ecc_key key;
	int error;
	SetUp();
	if ((error = ecc_make_key(0, 0, size, &key)) == CRYPT_OK)
		Give(&key, to);
	return error;
}

int t7_ecc_export(unsigned char *out, unsigned long *size, int type, const GameEccKey *from)
{
	ecc_key key;
	SetUp();
	Take(from, &key);
	return ecc_export(out, size, type, &key);
}

/* A public key. libtomcrypt checks that it is a point of the curve, its numbers taken modulo the prime; here they must
   also be in range, as the standard asks (SP 800-56A 5.6.2.3.3), and it must be written the one way ecc_export writes a
   public key, with nothing but the zeros the game sends after it. The original took private keys too, and both versions
   read a byte they never set when the key's kind is left empty. */
static int IsStrictPublicKey(const unsigned char *in, unsigned long size, ecc_key *key)
{
	unsigned char again[256];
	unsigned long length = sizeof(again), i;
	void *prime;
	int right = 0;
	if (key->type != PK_PUBLIC || ecc_export(again, &length, PK_PUBLIC, key) != CRYPT_OK || length > size)
		return 0;
	for (i = 0; i < size; ++i)
		if (in[i] != (i < length ? again[i] : 0))
			return 0;
	if (ltc_mp.init(&prime) != CRYPT_OK)
		return 0;
	if (ltc_mp.read_radix(prime, key->dp->prime, 16) == CRYPT_OK)
		right = ltc_mp.compare_d(key->pubkey.x, 0) != LTC_MP_LT && ltc_mp.compare_d(key->pubkey.y, 0) != LTC_MP_LT &&
		        ltc_mp.compare(key->pubkey.x, prime) == LTC_MP_LT && ltc_mp.compare(key->pubkey.y, prime) == LTC_MP_LT;
	ltc_mp.deinit(prime);
	return right;
}

int t7_ecc_import(const unsigned char *in, unsigned long size, GameEccKey *to)
{
	ecc_key key;
	int error;
	SetUp();
	if ((error = ecc_import(in, size, &key)) != CRYPT_OK)
		return error;
	if (!IsStrictPublicKey(in, size, &key)) {
		ecc_free(&key);
		return CRYPT_INVALID_PACKET;
	}
	Give(&key, to);
	return CRYPT_OK;
}

void t7_ecc_free(const GameEccKey *from)
{
	ecc_key key;
	SetUp();
	Take(from, &key);
	ecc_free(&key);
}

int t7_ecc_shared_secret(const GameEccKey *own, const GameEccKey *theirs, unsigned char *out, unsigned long *size)
{
	ecc_key ours, peers;
	SetUp();
	Take(own, &ours);
	Take(theirs, &peers);
	return ecc_shared_secret(&ours, &peers, out, size);
}

int t7_ecc_verify_hash(const unsigned char *sig, unsigned long sigSize, const unsigned char *hash, unsigned long hashSize, int *stat,
                       const GameEccKey *from)
{
	ecc_key key;
	SetUp();
	Take(from, &key);
	return ecc_verify_hash(sig, sigSize, hash, hashSize, stat, &key);
}
