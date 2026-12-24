#pragma once
/* What rng_get_bytes.c and mp_int's readers take from it. */
typedef unsigned long long HCRYPTPROV;
#define WINAPI
#define TRUE 1
#define MS_DEF_PROV "Microsoft Base Cryptographic Provider v1.0"
#define PROV_RSA_FULL 1
#define CRYPT_VERIFYCONTEXT 0xF0000000
#define CRYPT_MACHINE_KEYSET 0x20
#define CRYPT_NEWKEYSET 8
int CryptAcquireContextA(HCRYPTPROV *, const char *, const char *, unsigned long, unsigned long);
#define CryptAcquireContext CryptAcquireContextA
int CryptGenRandom(HCRYPTPROV, unsigned long, unsigned char *);
int CryptReleaseContext(HCRYPTPROV, unsigned long);
