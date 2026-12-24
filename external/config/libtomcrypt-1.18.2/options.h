/* libtomcrypt 1.18.2 and libtommath 1.3.0 for the enhanced build (included ahead of every file of theirs): what the game
   and DemonWare use, and nothing else. This repo's own. */
#pragma once
#include <malloc.h>

#define LTC_NOTHING    /* only what is named here */
#define LTC_RIJNDAEL
#define LTC_CTR_MODE
#define LTC_MD5
#define LTC_SHA1
#define LTC_SHA256
#define LTC_TIGER
#define LTC_HMAC
#define LTC_HASH_HELPERS
#define LTC_MRSA
#define LTC_PKCS_1
#define LTC_MPI
#define LTC_MECC
#define LTC_NO_CURVES  /* 1.10's curves: P-224 for players' sessions, P-192 for the publisher's files */
#define LTC_ECC192
#define LTC_ECC224
#define LTC_ECC256
#define LTC_ECC384
#define LTC_ECC521
#define LTC_DER
#define LTM_DESC
#define LTC_NO_FILE
#define LTC_NO_TEST
#define LTC_CLEAN_STACK
#define ARGTYPE 4      /* a null argument is an error returned, not an abort */
#define LTC_NO_ASM

/* the exe's names belong to enhanced/crypto/libtom.cpp */
#define ecc_make_key ltc1182_ecc_make_key
#define ecc_export ltc1182_ecc_export
#define ecc_import ltc1182_ecc_import
#define ecc_free ltc1182_ecc_free
#define ecc_shared_secret ltc1182_ecc_shared_secret
#define ecc_verify_hash ltc1182_ecc_verify_hash
#define rsa_import ltc1182_rsa_import
#define rsa_free ltc1182_rsa_free
#define rsa_verify_hash_ex ltc1182_rsa_verify_hash_ex
#define rsa_encrypt_key_ex ltc1182_rsa_encrypt_key_ex
#define pkcs_1_pss_decode ltc1182_pkcs_1_pss_decode
#define pkcs_1_mgf1 ltc1182_pkcs_1_mgf1
#define zeromem ltc1182_zeromem
#define ctr_start ltc1182_ctr_start
#define ctr_encrypt ltc1182_ctr_encrypt
#define md5_init ltc1182_md5_init
#define md5_process ltc1182_md5_process
#define md5_done ltc1182_md5_done
#define sha1_init ltc1182_sha1_init
#define sha1_process ltc1182_sha1_process
#define sha1_done ltc1182_sha1_done
#define hmac_init ltc1182_hmac_init
#define hmac_process ltc1182_hmac_process
#define hmac_done ltc1182_hmac_done
#define hash_memory ltc1182_hash_memory
#define error_to_string ltc1182_error_to_string
#define hash_is_valid ltc1182_hash_is_valid
#define hash_descriptor ltc1182_hash_descriptor
#define cipher_descriptor ltc1182_cipher_descriptor
#define prng_descriptor ltc1182_prng_descriptor
#define ltc_mp ltc1182_mp
