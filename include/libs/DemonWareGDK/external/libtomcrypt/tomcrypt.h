// Demonware's libtomcrypt, as the Store build has it (reconstructed). Names and member order are the PS4 beta's
// (analysis/PS4_Beta_Release: DWARF types ltc_math_descriptor and rsa_key, libs/DemonWare/external/libtomcrypt);
// the Store build is MSVC x64, so `unsigned long` is 32 bits. Only what the reconstructed functions use.
#pragma once

enum
{
	CRYPT_OK = 0,
	CRYPT_INVALID_PACKET = 7,
	CRYPT_INVALID_HASH = 11,
	CRYPT_MEM = 13,
};

enum
{
	PK_PUBLIC = 0,
};

struct rsa_key
{
	int type;
	void *e, *d, *N, *p, *q, *qP, *dP, *dQ;
};

// The math descriptor (ltc_mp, a copy of LibTomMath's made at fast file load): function pointers, 8 bytes each.
// Offsets the Store build uses: count_bits 0x68, unsigned_size 0x88, rsa_me 0x160.
struct ltc_math_descriptor
{
	const char *name;
	int bits_per_digit;
	void *init, *init_copy, *deinit, *neg, *copy, *set_int, *get_int, *get_digit, *get_digit_count, *compare,
	    *compare_d;
	int (*count_bits)(void *a);
	void *twoexpt, *read_radix, *write_radix;
	unsigned long (*unsigned_size)(void *a);
	void *unsigned_write, *unsigned_read, *add, *addi, *sub, *subi, *mul, *muli, *sqr, *div, *div_2, *modi, *gcd,
	    *lcm, *mulmod, *invmod, *montgomery_setup, *montgomery_normalization, *montgomery_reduce, *montgomery_deinit,
	    *exptmod, *isprime, *ecc_ptmul, *ecc_ptadd, *ecc_map, *rsa_keygen;
	int (*rsa_me)(const unsigned char *in, unsigned long inlen, unsigned char *out, unsigned long *outlen, int which,
	              rsa_key *key);
};

extern "C" ltc_math_descriptor ltc_mp;

extern "C" int hash_is_valid(int idx);
extern "C" void *libTomCryptMalloc(unsigned long long size);
extern "C" void libTomCryptFree(void *p);
extern "C" int pkcs_1_pss_decode(const unsigned char *msghash, unsigned long msghashlen, const unsigned char *sig,
                                 unsigned long siglen, unsigned long saltlen, int hash_idx, unsigned long modulus_bitlen,
                                 int *res);
extern "C" int rsa_verify_hash(const unsigned char *sig, unsigned long siglen, const unsigned char *hash,
                               unsigned long hashlen, int hash_idx, unsigned long saltlen, int *stat, rsa_key *key);
