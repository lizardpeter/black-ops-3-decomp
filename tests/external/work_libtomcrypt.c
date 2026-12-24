/* Hashes, AES in counter mode, HMAC, Yarrow, RSA and elliptic-curve keys and signatures, and every ASN.1 type, good and damaged. */
#include "tomcrypt.h"
#include "work.h"
#define EXE(type, at) (*(type *)(u64)(at))
static u8 in[5000], out[5000], more[5000];
static prng_state random_state;
static int s_sha1, s_md5, s_sha256, s_tiger, s_aes, s_yarrow;

static void Item(ltc_asn1_list *list, int at, int type, const void *data, unsigned long size)
{
	list[at].type = type, list[at].data = (void *)data, list[at].size = size, list[at].used = 0;
}
static const struct ltc_prng_descriptor s_yarrow_desc = {"yarrow", 64, yarrow_start, yarrow_add_entropy, yarrow_ready, yarrow_read, yarrow_done, yarrow_export, yarrow_import, yarrow_test};

static void Setup(void)
{
	u64 at;
	int i;
	/* the exe's table of bignum functions, for it and for this library's own functions the exe doesn't have */
	EXE(ltc_math_descriptor, 0x15A407840) = ltc_mp = EXE(ltc_math_descriptor, 0x142DE8150);
	s_tiger = register_hash(&EXE(struct ltc_hash_descriptor, 0x142DECAA0));
	s_sha1 = register_hash(&EXE(struct ltc_hash_descriptor, 0x142DECA20));
	for (at = 0x142DE8000; EXE(u64, at) != 0x142DEC9C0; at += 8)
		;
	s_md5 = register_hash((void *)at);
	s_sha256 = register_hash(&EXE(struct ltc_hash_descriptor, 0x142DE82E0));
	register_hash(&EXE(struct ltc_hash_descriptor, 0x142DECA20));
	s_aes = register_cipher(&EXE(struct ltc_cipher_descriptor, 0x142DE8490));
	register_cipher(&EXE(struct ltc_cipher_descriptor, 0x142DE8490));
	register_prng(&EXE(struct ltc_prng_descriptor, 0x142DEC9D0));
	s_yarrow = register_prng(&s_yarrow_desc);
	memcpy(hash_descriptor, (void *)0x1435A8820, 0x1000);
	memcpy(cipher_descriptor, (void *)0x1435A7520, 0x1300);
	memcpy(prng_descriptor, (void *)0x1435A9820, 0xA00);
	find_hash("sha1"), find_hash("none"), find_cipher("aes"), find_cipher("none"), find_prng("sprng"), find_prng("yarrow"), find_prng("none"), find_hash("sha256"), find_hash("tiger");
	for (i = -1; i < 34; i += 3)
		hash_is_valid(i), cipher_is_valid(i), prng_is_valid(i);
	hash_is_valid(0), cipher_is_valid(0), prng_is_valid(0);
	for (i = -1; i < 40; i++)
		error_to_string(i);
}
static void Hashes(int i)
{
	int h = i % 4, n = Random(i % 9 ? 300 : 3000), k, step;
	hash_state s;
	unsigned long size = 64;
	hmac_state m;
	const struct ltc_hash_descriptor *d = &hash_descriptor[h];
	Fill(in, n, i % 6);
	d->init(&s);
	step = 1 + Random(200);
	for (k = 0; k < n; k += step)
		d->process(&s, in + k, n - k < step ? n - k : step);
	d->done(&s, out);
	sha224_init(&s), sha256_process(&s, in, n), sha224_done(&s, out);
	size = i % 7 ? 64 : 10;
	hash_memory(i % 31 ? h : 9, in, n, out, &size);
	k = 1 + Random(i & 1 ? 64 : 200);
	if (hmac_init(&m, i % 29 ? h : 7, in + 100, k) == 0) {
		hmac_process(&m, in, n), hmac_process(&m, in + 5, 3);
		size = i % 5 ? 64 : 1 + Random(12);
		hmac_done(&m, out, &size);
	}
	FailAllocation(1 + i % 3), size = 64, hash_memory(h, in, 5, out, &size);
	if (hmac_init(&m, h, in, 100) == 0)
		FailAllocation(1 + i % 2), hmac_done(&m, out, &size);
	FailAllocation(0);
	if (h == s_tiger || h == s_sha1 || h == s_sha256 || h == s_md5) {
		d->init(&s);
		*(int *)((u8 *)&s + 0) = 0;
	}
	sha1_test(), md5_test(), sha256_test(), sha224_test(), tiger_test(), rijndael_test(), yarrow_test();
}
static void Aes(int i)
{
	static const int sizes[] = {16, 24, 32, 17, 8};
	symmetric_key key;
	symmetric_CTR c;
	int size = sizes[i % 5], n, k = Random(40) + 1, t;
	Fill(in, 700, 1);
	rijndael_keysize(&k), k = 8, rijndael_keysize(&k), k = 27, rijndael_keysize(&k), k = 16, rijndael_keysize(&k);
	if (rijndael_setup(in, size, i % 11 ? 0 : i % 3 ? 10 + (size - 16) / 4 : 5, &key) == 0) {
		rijndael_ecb_encrypt(in + 32, out, &key), rijndael_ecb_decrypt(out, more, &key), rijndael_ecb_decrypt(in + 50, more, &key);
		rijndael_done(&key);
	}
	if (i % 4 == 0)
		memset(in + 40, 0xFF, 16);
	if (ctr_start(i % 13 ? s_aes : 5, in + 40, in, size, 0, i & 1, &c) == 0) {
		for (k = 0; k < 6; k++) {
			n = k == 2 ? 0 : k & 1 ? 16 * (1 + Random(5)) : Random(120);
			ctr_encrypt(in + 60, out, n, &c);
		}
		c.padlen = i % 17 ? c.padlen : 40, ctr_encrypt(in, out, 20, &c);
		ctr_done(&c);
	}
}
static void Yarrow(int i)
{
	prng_state p;
	unsigned long size;
	Fill(in, 200, 1);
	yarrow_start(&p), yarrow_add_entropy(in, 1 + Random(100), &p), yarrow_ready(&p);
	yarrow_read(out, 1 + Random(100), &p);
	size = i % 4 ? 64 : 63, yarrow_export(out, &size, &p);
	yarrow_import(in, i % 5 ? 64 : 60, &p), yarrow_read(out, 32, &p), yarrow_done(&p);
	yarrow_start(&p), p.yarrow.cipher = i % 6 ? p.yarrow.cipher : 9, p.yarrow.hash = i % 7 ? p.yarrow.hash : 30, yarrow_add_entropy(in, 5, &p), yarrow_ready(&p);
	sprng_start(&p), sprng_add_entropy(in, 3, &p), sprng_ready(&p), sprng_done(&p), sprng_import(in, 3, &p), sprng_test();
	size = 5, sprng_export(out, &size, &p);
	Fill(out, 20, 1), zeromem(out, 20);
}
static void Rsa(int i)
{
	static u8 key_text[3000], public_text[1000], hash[64], sig[600];
	unsigned long text_size = sizeof key_text, public_size = sizeof public_text, size, n;
	rsa_key key, half, read;
	int stat, k, h = i % 4;
	Fill(hash, 64, 1);
	if (i == 0)
		rsa_make_key(&random_state, s_yarrow, 5, 3, &key), rsa_make_key(&random_state, s_yarrow, 128, 4, &key), rsa_make_key(&random_state, 9, 128, 3, &key);
	if (rsa_make_key(&random_state, s_yarrow, i % 3 ? 128 : 160, i & 1 ? 65537 : 3, &key))
		return;
	n = mp_unsigned_bin_size(key.N);
	rsa_export(key_text, &text_size, PK_PRIVATE, &key), rsa_export(public_text, &public_size, PK_PUBLIC, &key);
	if (rsa_import(key_text, text_size, &read) == 0) {
		Fill(in, 40, 2);
		in[0] = 0;
		size = n, rsa_exptmod(in, 100, out, &size, PK_PUBLIC, &read), size = n, rsa_exptmod(out, n, more, &size, PK_PRIVATE, &read);
		size = 5, rsa_exptmod(in, 100, out, &size, PK_PUBLIC, &read), size = n, rsa_exptmod(in, 100, out, &size, 7, &read);
		size = n, memset(in, 0xFF, n), rsa_exptmod(in, n, out, &size, PK_PUBLIC, &read), memset(in, 0, n);
		rsa_free(&read);
	}
	if (rsa_import(public_text, public_size, &half) == 0) {
		size = n, rsa_exptmod(in, 100, out, &size, PK_PRIVATE, &half);
		for (k = 0; k < 6; k++) {
			size = k == 1 ? 10 : 600;
			Fill(in, 200, 1);
			if (rsa_encrypt_key(in, k == 2 ? 200 : 1 + Random(60), out, &size, k & 1 ? in + 100 : 0, k & 1 ? 9 : 0, &random_state, k == 3 ? 20 : s_yarrow, k == 4 ? 20 : h, &half) == 0)
				size = 600;
		}
		for (k = 0; k < 9; k++) {
			unsigned long length = hash_descriptor[h].hashsize;
			size = sizeof sig;
			if (rsa_sign_hash(hash, length, sig, &size, &random_state, s_yarrow, h, 8, &key))
				break;
			if (k == 1) sig[Random(size)] ^= 1 << Random(8);
			if (k == 2) hash[3] ^= 1;
			if (k == 3) memset(sig, 0, size);
			if (k == 4) memset(sig, 0xFF, size);
			rsa_verify_hash(sig, k == 5 ? size - 1 : size, hash, length, k == 6 ? 20 : h, k == 7 ? 9 : k == 8 ? 0 : 8, &stat, &half);
		}
		rsa_free(&half);
	}
	{ /* the form OpenSSL and the game's files have it in: SEQUENCE { SEQUENCE { OID, NULL }, BIT STRING { the key } } */
		static u8 bits[8000], wrapped[1200];
		unsigned long oid[7] = {1, 2, 840, 113549, 1, 1, 1}, wrapped_size = sizeof wrapped;
		ltc_asn1_list kind[2];
		for (k = 0; k < public_size * 8; k++)
			bits[k] = public_text[k / 8] >> 7 - k % 8 & 1;
		Item(kind, 0, LTC_ASN1_OBJECT_IDENTIFIER, oid, 7), Item(kind, 1, LTC_ASN1_NULL, 0, 0);
		if (der_encode_sequence_multi(wrapped, &wrapped_size, LTC_ASN1_SEQUENCE, 2UL, kind, LTC_ASN1_BIT_STRING, public_size * 8, bits, LTC_ASN1_EOL, 0UL, (void *)0) == 0)
			for (k = 0; k < 4; k++) {
				if (rsa_import(wrapped, wrapped_size, &read) == 0)
					rsa_free(&read);
				wrapped[k == 0 ? 28 : k == 1 ? 25 : Random(30)] ^= 1 << Random(8);
			}
	}
	for (k = 0; k < 12; k++) {
		u8 *text = k & 1 ? key_text : public_text;
		u32 at = Random(k < 6 ? 40 : k & 1 ? text_size : public_size), was = text[at];
		text[at] ^= 1 << Random(8);
		if (rsa_import(text, (k & 1 ? text_size : public_size) - (k % 5 == 0), &read) == 0)
			rsa_free(&read);
		text[at] = was;
	}
	for (k = 1; k < 30; k += 2) {
		FailAllocation(k);
		if (rsa_import(k & 2 ? key_text : public_text, k & 2 ? text_size : public_size, &read) == 0)
			FailAllocation(0), rsa_free(&read);
	}
	FailAllocation(0);
	rsa_free(&key);
}
static void Padding(int i)
{
	unsigned long size, bits = 1024 + (i % 4 ? 0 : Random(16));
	int res, h = i % 4;
	Fill(in, 200, 1);
	pkcs_1_mgf1(i % 13 ? h : 8, in, 1 + Random(40), out, 1 + Random(300));
	size = i % 9 ? 200 : 20, pkcs_1_oaep_encode(in, i % 7 ? Random(70) : 120, i & 1 ? in + 90 : 0, i & 1 ? 1 + Random(30) : 0, bits, &random_state, s_yarrow, h, out, &size);
	size = 200;
	if (pkcs_1_pss_encode(in, hash_descriptor[h].hashsize, 10, &random_state, s_yarrow, h, bits, out, &size) == 0) {
		if (i % 5 == 1) out[Random(size)] ^= 1 << Random(8);
		if (i % 5 == 2) in[0]++;
		pkcs_1_pss_decode(in, hash_descriptor[h].hashsize, out, i % 11 ? size : size + 1, i % 5 == 3 ? 11 : 10, i % 17 ? h : 9, bits, &res);
	}
	rand_prime(&bits, 0, 0, 0) /* refused */;
}
static void Numbers(int i)
{
	void *a, *b, *c, *d = 0;
	char text[600];
	mp_init_multi(&a, &b, &c, NULL);
	Fill(in, 60, 1), mp_read_unsigned_bin(a, in, 1 + Random(60)), mp_read_unsigned_bin(b, in + 5, 1 + Random(30));
	ltc_mp.neg(a, c), ltc_mp.init_copy(&d, a), ltc_mp.get_int(a), ltc_mp.write_radix(a, text, 10 + i % 7), ltc_mp.addi(a, 1 + Random(1 << 28), c), ltc_mp.muli(a, 1 + Random(1 << 28), c);
	ltc_mp.modi(a, 1 + Random(1 << 28), &(unsigned long){0}), ltc_mp.subi(a, 1 + Random(1 << 28), c), ltc_mp.twoexpt(c, Random(300)), ltc_mp.gcd(a, b, c), ltc_mp.lcm(a, b, c), ltc_mp.div_2(a, c);
	ltc_mp.compare_d(a, 5), ltc_mp.compare(a, b), ltc_mp.compare(b, a), ltc_mp.compare(a, a), ltc_mp.set_int(c, 7), ltc_mp.compare_d(c, 7), ltc_mp.compare_d(c, 9), ltc_mp.get_digit(a, 0), ltc_mp.get_digit(a, 500);
	mp_clear(d);
	mp_read_radix(c, "0", 10), mp_montgomery_setup(c, &d); /* refused */
	FailAllocation(1), ltc_mp.montgomery_setup(a, &d), FailAllocation(1), ltc_mp.init(&d), FailAllocation(2), ltc_mp.init(&d), FailAllocation(0);
	mp_clear_multi(a, b, c, NULL);
}
static void Curves(int i)
{
	static const int sizes[] = {24, 28, 32, 48, 65, 20, 66};
	static u8 mine[400], theirs[400], sig[300], a[100], b[100], hash[70];
	ecc_key key, other, read;
	unsigned long n = 400, m = 400, s = sizeof sig, size;
	int k, stat, bytes = sizes[i < 7 ? i : Random(4)];
	if (ecc_make_key(&random_state, i % 10 ? s_yarrow : 9, bytes, &key))
		return;
	if (ecc_make_key(&random_state, s_yarrow, bytes, &other) == 0) {
		ecc_export(mine, &n, PK_PRIVATE, &key), ecc_export(theirs, &m, PK_PUBLIC, &other), ecc_export(theirs, &m, PK_PRIVATE, &other);
		m = 400, ecc_export(theirs, &m, PK_PUBLIC, &other);
		size = 8, ecc_export(out, &size, PK_PUBLIC, &key);
		size = sizeof a, ecc_shared_secret(&key, &other, a, &size), size = sizeof b, ecc_shared_secret(&other, &key, b, &size), size = 4, ecc_shared_secret(&other, &key, b, &size);
		Fill(hash, 70, 1);
		for (k = 0; k < 6; k++) {
			s = sizeof sig;
			if (ecc_sign_hash(hash, k == 5 ? 64 : 20, sig, &s, &random_state, s_yarrow, &key))
				break;
			if (k == 1) sig[4 + Random(s - 4)] ^= 1 << Random(8);
			if (k == 2) hash[4] ^= 4;
			if (k == 3) sig[Random(4)]++;
			ecc_verify_hash(sig, s, hash, k == 5 ? 64 : 20, &stat, k == 4 ? &other : &key);
		}
		if (ecc_import(mine, n, &read) == 0)
			ecc_free(&read);
		if (ecc_import(theirs, m, &read) == 0) {
			size = 4, ecc_shared_secret(&read, &key, a, &size), size = 400, ecc_export(out, &size, PK_PRIVATE, &read);
			ecc_free(&read);
		}
		for (k = 0; k < 6; k++) {
			theirs[Random(m)] ^= 1 << Random(8);
			if (ecc_import(theirs, m - Random(2), &read) == 0)
				ecc_free(&read);
			FailAllocation(1 + Random(12));
			if (ecc_import(mine, n, &read) == 0)
				FailAllocation(0), ecc_free(&read);
			FailAllocation(0);
		}
		ecc_free(&other);
	}
	{
		ecc_point *p = ltc_ecc_new_point(), *q = ltc_ecc_new_point();
		void *prime, *digit;
		mp_init(&prime), mp_read_radix(prime, (char *)ltc_ecc_sets[key.idx].prime, 64);
		mp_set(q->x, 5), mp_set(q->y, 7), mp_set(q->z, 1);
		ltc_ecc_mulmod(key.k, &key.pubkey, p, prime, i & 1);
		mp_montgomery_setup(prime, &digit), ltc_ecc_projective_add_point(p, q, p, prime, digit), ltc_ecc_projective_add_point(&key.pubkey, &key.pubkey, p, prime, digit);
		ltc_ecc_map(p, prime, digit), mp_montgomery_free(digit);
		mp_set(q->z, 3), ltc_ecc_mulmod(q->z, &key.pubkey, p, prime, 1), mp_set(q->z, i % 9), i % 9 ? ltc_ecc_mulmod(q->z, &key.pubkey, p, prime, 0) : 0;
		mp_clear(prime), ltc_ecc_del_point(p), ltc_ecc_del_point(q);
	}
	ecc_free(&key);
}
extern int ltc_to_asn1(int);
static void Lengths(int i)
{
	static const unsigned long sizes[] = {0, 1, 5, 126, 127, 128, 200, 254, 255, 256, 300, 5000, 65534, 65535, 65536, 70000, 16777210, 16777300, 0xFFFFFFF0};
	unsigned long n = sizes[i % 19], out_size, words[5] = {i % 4, i % 39, 1u << i % 32, 127, 16384 << i % 14};
	static u8 long_text[70100];
	void *a;
	ltc_asn1_list list[14];
	int k;
	Processor(i), memset(long_text, 'A', sizeof long_text);
	ltc_to_asn1(i % 15), der_length_bit_string(n, &out_size), der_length_octet_string(n, &out_size);
	if (n < 70100)
		der_length_ia5_string(long_text, n, &out_size), der_length_printable_string(long_text, n, &out_size), long_text[n / 2] = 200, der_length_ia5_string(long_text, n, &out_size), der_length_printable_string(long_text, n, &out_size);
	der_length_object_identifier(words, i % 6, &out_size), out_size = i % 40, der_encode_object_identifier(words, 5, out, &out_size), out_size = 60, der_encode_object_identifier(words, 5, out, &out_size);
	mp_init(&a), mp_set(a, i * 37 % 300), ltc_mp.neg(a, a);
	for (k = 0; k < 5; k++) {
		out_size = k == 3 ? 3 : sizeof out, der_encode_integer(a, out, &out_size), der_length_integer(a, &out_size);
		out_size = sizeof out;
		if (der_encode_integer(a, out, &out_size) == 0)
			der_decode_integer(out, out_size, a), der_decode_integer(out, out_size - 1, a), out[1] ^= 0x80, der_decode_integer(out, out_size, a);
		Fill(in, 700, 1), mp_read_unsigned_bin(a, in, k == 0 ? 130 : k == 1 ? 300 : 1 + Random(40)), k & 1 ? ltc_mp.neg(a, a) : 0;
	}
	mp_clear(a);
	for (k = 0; k < 14; k++)
		Item(list, k, k, long_text, k == LTC_ASN1_OBJECT_IDENTIFIER ? 0 : 1);
	der_length_sequence(list, 14, &out_size), der_length_sequence(list + 3, 2, &out_size);
	Item(list, 0, LTC_ASN1_OCTET_STRING, long_text, n), der_length_sequence(list, 1, &out_size);
	FailAllocation(1 + i % 5), ltc_ecc_new_point(), FailAllocation(0);
	zeromem(out, i % 9);
}
static void Asn1(int i)
{
	static u8 bits[300], octets[300], ia5[300], printable[300], bits_back[300], octets_back[300], ia5_back[300], printable_back[300];
	unsigned long words[6] = {1, 2, 840, 113549, 1, 1 + Random(1 << Random(31))}, words_back[6], number = Random(0) >> Random(32), number_back, n = sizeof out, k, m, size;
	unsigned long nbits = 1 + Random(i % 5 ? 60 : 280), noctets = 1 + Random(i % 5 ? 60 : 280), nia5 = 1 + Random(i % 4 ? 40 : 280), nprintable = 1 + Random(i % 4 ? 40 : 280);
	ltc_utctime when = {Random(100), 1 + Random(12), 1 + Random(28), Random(24), Random(60), Random(60), Random(2), Random(12), Random(60)}, when_back;
	ltc_asn1_list list[10], inner[4], choice[14], set[4];
	void *big, *big_back;
	mp_init_multi(&big, &big_back, NULL);
	Fill(in, 200, 1), mp_read_unsigned_bin(big, in, i % 3 ? Random(20) : Random(190));
	for (k = 0; k < nbits; k++) bits[k] = Random(2);
	Fill(octets, noctets, 1);
	for (k = 0; k < nia5; k++) ia5[k] = i % 23 ? 32 + Random(95) : 200;
	for (k = 0; k < nprintable; k++) printable[k] = i % 29 ? "ABZaz09 '()+,-./:=?"[Random(19)] : '!';
	for (k = 0; k < 256; k += 1 + Random(3))
		der_ia5_char_encode(k), der_ia5_value_decode(k), der_printable_char_encode(k), der_printable_value_decode(k);
	Item(inner, 0, LTC_ASN1_SHORT_INTEGER, &number, 1);
	Item(inner, 1, LTC_ASN1_NULL, 0, 0);
	Item(inner, 2, LTC_ASN1_OBJECT_IDENTIFIER, words, 6);
	der_length_sequence(inner, 3, &size), der_length_object_identifier(words, 6, &size), der_length_object_identifier(words, 1, &size), der_length_short_integer(number, &size), der_length_utctime(&when, &size);
	size = 0, der_length_object_identifier((words[0] = i % 4, words[1] = Random(50), words), 6, &size), words[0] = 1, words[1] = 2;
	/* a sequence of everything */
	n = i % 17 ? sizeof out : Random(300);
	if (der_encode_sequence_multi(out, &n, LTC_ASN1_INTEGER, 1UL, big, LTC_ASN1_SHORT_INTEGER, 1UL, &number, LTC_ASN1_BIT_STRING, nbits, bits, LTC_ASN1_OCTET_STRING, noctets, octets,
	                              LTC_ASN1_NULL, 0UL, (void *)0, LTC_ASN1_OBJECT_IDENTIFIER, 6UL, words, LTC_ASN1_IA5_STRING, nia5, ia5, LTC_ASN1_PRINTABLE_STRING, nprintable, printable,
	                              LTC_ASN1_UTCTIME, 1UL, &when, LTC_ASN1_SEQUENCE, 3UL, inner, LTC_ASN1_EOL, 0UL, (void *)0) == 0)
		for (m = 0; m < 7; m++) {
			static unsigned long inner_words[10], inner_number;
			ltc_asn1_list back[4];
			if (m)
				out[m < 4 ? Random(12) : Random(n)] ^= 1 << Random(8);
			Item(back, 0, LTC_ASN1_SHORT_INTEGER, &inner_number, 1);
			Item(back, 1, LTC_ASN1_NULL, 0, 0);
			Item(back, 2, LTC_ASN1_OBJECT_IDENTIFIER, inner_words, 10);
			der_decode_sequence_multi(out, n - Random(2) * (m > 5), LTC_ASN1_INTEGER, 1UL, big_back, LTC_ASN1_SHORT_INTEGER, 1UL, &number_back, LTC_ASN1_BIT_STRING, m == 2 ? 20UL : 300UL, bits_back,
			                          LTC_ASN1_OCTET_STRING, m == 3 ? 20UL : 300UL, octets_back, LTC_ASN1_NULL, 0UL, (void *)0, LTC_ASN1_OBJECT_IDENTIFIER, m == 4 ? 3UL : 6UL, words_back,
			                          LTC_ASN1_IA5_STRING, m == 5 ? 10UL : 300UL, ia5_back, LTC_ASN1_PRINTABLE_STRING, 300UL, printable_back, LTC_ASN1_UTCTIME, 1UL, &when_back,
			                          LTC_ASN1_SEQUENCE, 3UL, back, LTC_ASN1_EOL, 0UL, (void *)0);
		}
	n = sizeof out, der_encode_short_integer(number, out, &n), n = 2, der_encode_short_integer(number, out, &n);
	n = i % 7 ? 40 : 10;
	if (der_encode_utctime(&when, out, &n) == 0) {
		static const char *forms[] = {"9501010000Z", "950101000000Z", "9501010000+0130", "9501010000-0130", "950101000000+0130", "950101000000-0130", "95A1010000Z", "9501"};
		der_decode_utctime(out, &n, &when_back);
		for (m = 0; m < 8; m++) {
			more[0] = 0x17, more[1] = strlen(forms[m]), memcpy(more + 2, forms[m], more[1]), n = more[1] + 2, der_decode_utctime(more, &n, &when_back);
			n = 9, der_decode_utctime(more, &n, &when_back);
		}
	}
	/* one of several: every type, at the place of each */
	Item(choice, 0, LTC_ASN1_PRINTABLE_STRING, printable_back, 300);
	Item(choice, 1, LTC_ASN1_IA5_STRING, ia5_back, 300);
	Item(choice, 2, LTC_ASN1_SHORT_INTEGER, &number_back, 1);
	Item(choice, 3, LTC_ASN1_BIT_STRING, bits_back, 300);
	Item(choice, 4, LTC_ASN1_OCTET_STRING, octets_back, 300);
	Item(choice, 5, LTC_ASN1_NULL, 0, 0);
	Item(choice, 6, LTC_ASN1_OBJECT_IDENTIFIER, words_back, 6);
	Item(choice, 7, LTC_ASN1_UTCTIME, &when_back, 1);
	Item(choice, 8, LTC_ASN1_INTEGER, big_back, 1);
	Item(choice, 9, LTC_ASN1_SEQUENCE, inner, 3);
	for (m = 0; m < 10; m++) {
		n = sizeof out;
		switch (m) {
		case 0: der_encode_printable_string(printable, nprintable, out, &n); break;
		case 1: der_encode_ia5_string(ia5, nia5, out, &n); break;
		case 2: der_encode_short_integer(number, out, &n); break;
		case 3: der_encode_bit_string(bits, nbits, out, &n); break;
		case 4: der_encode_octet_string(octets, noctets, out, &n); break;
		case 5: out[0] = 5, out[1] = 0, n = 2; break;
		case 6: der_encode_object_identifier(words, 6, out, &n); break;
		case 7: der_encode_utctime(&when, out, &n); break;
		case 8: der_encode_integer(big, out, &n); break;
		case 9: der_encode_sequence_ex(inner, 3, out, &n, LTC_ASN1_SEQUENCE); break;
		}
		k = n, der_decode_choice(out, &k, choice, i % 13 ? 10 : 3);
		if (m == 0) size = 300, der_decode_printable_string(out, n, more, &size), size = 1, der_decode_printable_string(out, n, more, &size);
		if (m == 1) size = 300, der_decode_ia5_string(out, n, more, &size), size = 1, der_decode_ia5_string(out, n, more, &size);
		if (m == 3) size = 300, der_decode_bit_string(out, n, more, &size), size = 1, der_decode_bit_string(out, n, more, &size);
		out[Random(3)] ^= 1 << Random(8), size = 300, der_decode_printable_string(out, n, more, &size), size = 300, der_decode_ia5_string(out, n, more, &size), size = 300, der_decode_bit_string(out, n, more, &size);
		k = n, der_decode_choice(out, &k, choice, 9);
	}
	/* sets */
	{
		ltc_asn1_list many[12];
		for (k = 0; k < 12; k++) {
			if (Random(2)) memcpy(octets + 9 * k, octets, 3);
			Item(many, k, LTC_ASN1_OCTET_STRING, octets + 9 * k, i & 1 ? 4 : i % 6 == 2 ? 120 + Random(20) : Random(9));
		}
		n = sizeof out, der_encode_setof(many, 1 + i % 12, out, &n), der_length_sequence(many, i % 12, &size);
		for (k = 0; k < 12; k++)
			Item(many, k, i & 1 ? LTC_ASN1_SHORT_INTEGER : LTC_ASN1_NULL, &number, 1);
		n = sizeof out, der_encode_setof(many, 1 + i % 12, out, &n), der_encode_set(many, 1 + i % 12, out, &n);
	}
	for (k = 0; k < 4; k++)
		Item(set, k, LTC_ASN1_OCTET_STRING, octets + 7 * k, 1 + Random(7));
	n = i % 11 ? sizeof out : 6, der_encode_setof(set, 4, out, &n);
	Item(set, 0, LTC_ASN1_IA5_STRING, ia5, nia5), Item(set, 1, LTC_ASN1_SHORT_INTEGER, &number, 1), Item(set, 2, LTC_ASN1_BIT_STRING, bits, nbits), Item(set, 3, LTC_ASN1_OCTET_STRING, octets, noctets);
	n = sizeof out;
	if (der_encode_set(set, 4, out, &n) == 0) {
		Item(list, 0, LTC_ASN1_OCTET_STRING, octets_back, 300), Item(list, 1, LTC_ASN1_SHORT_INTEGER, &number_back, 1), Item(list, 2, LTC_ASN1_BIT_STRING, bits_back, 300), Item(list, 3, LTC_ASN1_IA5_STRING, ia5_back, 300);
		der_decode_sequence_ex(out, n, list, 4, 0), der_decode_sequence_ex(out, n, list, 4, 1);
	}
	Item(list, 0, LTC_ASN1_SEQUENCE, inner, 3), Item(list, 1, LTC_ASN1_SETOF, set, 0), Item(list, 2, 99, 0, 0);
	n = sizeof out, der_encode_sequence_ex(list, 1 + i % 3, out, &n, LTC_ASN1_SEQUENCE), der_length_sequence(list, 3, &size);
	mp_clear_multi(big, big_back, NULL);
}
__declspec(dllexport) int Work(void)
{
	int i;
	Setup();
	Fill(in, 100, 1);
	yarrow_start(&random_state), yarrow_add_entropy(in, 60, &random_state), yarrow_ready(&random_state);
	for (i = 0; i < 200; i++)
		Hashes(i);
	for (i = 0; i < 120; i++)
		Aes(i);
	for (i = 0; i < 60; i++)
		Yarrow(i);
	for (i = 0; i < 95; i++)
		Lengths(i);
	for (i = 0; i < 150; i++)
		Asn1(i);
	for (i = 0; i < 100; i++)
		Padding(i);
	for (i = 0; i < 40; i++)
		Numbers(i);
	for (i = 0; i < 6; i++)
		Rsa(i);
	for (i = 0; i < 24; i++)
		Curves(i);
	return i;
}
