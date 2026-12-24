/* Numbers of every size the library has a method for, small to 12000 bits, odd, even, negative and of special forms. */
#include "tommath.h"
#include "work.h"
#include <string.h>
static u8 bytes[4000], out[4000];
static char text[20000];
static void Number(mp_int *a, int bits)
{
	int n = (bits + 7) / 8, i, kind = Random(12);
	for (i = 0; i < n; i++)
		bytes[i] = kind == 0 ? 0xFF : kind == 1 ? 0 : kind == 2 ? (Random(8) ? 0 : Random(256)) : Random(256);
	if (n && !bytes[0])
		bytes[0] = 1;
	mp_read_unsigned_bin(a, bytes, n);
}
static void Inverse(mp_int *a, mp_int *m, mp_int *c)
{
	mp_int r; /* 0.39 never ends for a multiple of an odd modulus (B0151) */
	mp_init(&r);
	if (mp_mod(a, m, &r) == 0 && r.used)
		mp_invmod(a, m, c);
	mp_clear(&r);
}
static int Bits(void)
{
	static const int sizes[] = {0, 1, 8, 27, 28, 29, 56, 57, 160, 192, 224, 256, 511, 512, 513, 1024, 1023, 1500, 2048};
	return Random(4) ? sizes[Random(19)] : Random(1400);
}
static void Arithmetic(int i)
{
	mp_int a, b, c, d, e;
	mp_digit r;
	int k;
	mp_init_multi(&a, &b, &c, &d, &e, (void *)0);
	Number(&a, Bits()), Number(&b, Bits());
	if (Random(3) == 0) mp_neg(&a, &a);
	if (Random(3) == 0) mp_neg(&b, &b);
	if (Random(12) == 0) mp_copy(&a, &b);
	mp_add(&a, &b, &c), mp_sub(&a, &b, &c), mp_add(&a, &a, &d), mp_sub(&b, &a, &b), mp_add(&b, &a, &b);
	mp_mul(&a, &b, &c), mp_sqr(&a, &d);
	if (mp_div(&a, &b, &c, &d) == 0)
		mp_mul(&c, &b, &e), mp_add(&e, &d, &e), mp_cmp(&e, &a);
	mp_div(&a, &b, Random(2) ? &c : 0, Random(2) ? &d : 0), mp_div(&b, &a, &c, &d);
	mp_cmp(&a, &b), mp_cmp_mag(&a, &b), mp_cmp_d(&a, Random(100)), mp_cmp(&a, &a);
	for (k = 0; k < 4; k++) {
		mp_digit v = k == 0 ? 3 : k == 1 ? 1 << Random(28) : 1 + Random(0xFFFFFFF);
		mp_add_d(&a, v, &c), mp_sub_d(&a, v, &c), mp_mod_d(&a, v, &r), mp_div_d(&a, v, k == 3 ? 0 : &c, k == 2 ? 0 : &r);
		mp_mul_d(&a, v, &c);
	}
	mp_div_d(&a, 0, &c, &r), mp_mod_d(&a, 1, &r);
	mp_set(&c, Random(4)), mp_add_d(&c, 5, &d), mp_sub_d(&c, 2, &d), mp_neg(&c, &c), mp_add_d(&c, 1, &d), mp_add_d(&c, 5, &d), mp_sub_d(&c, 5, &d);
	mp_div_3(&a, &c, &r), mp_div_3(&a, 0, &r), mp_div_3(&b, &c, 0);
	mp_div_2(&a, &c), mp_mul_2(&a, &c), mp_div_2(&a, &a), mp_mul_2(&b, &b);
	for (k = 0; k < 5; k++) {
		int n = k == 0 ? 0 : Random(k == 1 ? 28 : 300);
		mp_mul_2d(&a, n, &c), mp_div_2d(&a, n, &c, k & 1 ? &d : 0), mp_mod_2d(&a, n, &c), mp_2expt(&c, n);
	}
	mp_div_2d(&a, -1, &c, &d), mp_mod_2d(&a, 5000, &c);
	mp_cnt_lsb(&a), mp_cnt_lsb(&c), mp_abs(&a, &c), mp_copy(&a, &a), mp_exch(&c, &d);
	mp_zero(&c), mp_cnt_lsb(&c), mp_mul(&a, &c, &d), mp_neg(&c, &d), mp_sqr(&c, &d), mp_lshd(&c, 2), mp_lshd(&a, 3), mp_rshd(&a, 2), mp_rshd(&a, 0), mp_rshd(&c, 2);
	mp_set_int(&c, Random(0)), mp_get_int(&c), mp_get_int(&a), mp_get_int(&d);
	mp_count_bits(&a), mp_unsigned_bin_size(&a);
	mp_to_unsigned_bin(&b, out);
	mp_clear_multi(&a, &b, &c, &d, &e, (void *)0);
	mp_clear(&a);
	if (mp_init_size(&a, Random(200)) == 0) {
		mp_init_copy(&b, &a), mp_grow(&a, a.alloc + Random(3) * 20), mp_clamp(&a), mp_clear(&a), mp_clear(&b);
	}
}
static void Modular(int i)
{
	static const int sizes[] = {28, 56, 112, 160, 192, 224, 256, 384, 512, 700, 1024};
	mp_int a, b, m, c, d;
	mp_digit rho;
	int bits = sizes[Random(i % 8 ? 7 : 11)], yes;
	mp_init_multi(&a, &b, &m, &c, &d, (void *)0);
	Number(&m, bits);
	switch (i % 7) {
	case 0: mp_2expt(&m, bits), mp_sub_d(&m, 1 + 2 * Random(1000), &m); break; /* 2^k - d */
	case 1: mp_2expt(&m, 28 * (2 + Random(12))), mp_sub_d(&m, 1 + 2 * Random(100000), &m); break; /* every digit but one full */
	case 2: mp_2expt(&m, bits), Number(&a, bits / 3), mp_sub(&m, &a, &m), mp_2expt(&a, bits); break; /* the upper half full */
	case 3: break;
	default: if (!(m.dp[0] & 1)) mp_add_d(&m, 1, &m);
	}
	Number(&a, bits + Random(9)), Number(&b, Random(3) ? bits : 5 + Random(200));
	if (Random(5) == 0) mp_neg(&b, &b);
	mp_exptmod(&a, &b, &m, &c);
	mp_mod(&a, &m, &a), mp_neg(&a, &d), mp_mod(&d, &m, &d);
	mp_mulmod(&a, &d, &m, &c), mp_sqrmod(&a, &m, &c), Inverse(&a, &m, &c), mp_gcd(&a, &m, &c), mp_gcd(&a, &b, &c), mp_lcm(&a, &b, &c);
	if (m.used && m.dp[0] & 1) {
		mp_montgomery_setup(&m, &rho), mp_montgomery_calc_normalization(&c, &m), mp_mul(&a, &d, &c);
		mp_montgomery_reduce(&c, &m, rho);
	}
	mp_montgomery_setup(&d, &rho);
	if (i % 7 == 1) {
		mp_dr_is_modulus(&m), mp_dr_setup(&m, &rho), mp_mod(&d, &m, &d), mp_mul(&a, &d, &c);
		if (m.used > 1) { /* which reads digits after the last, where products leave anything, and then may never end */
			mp_int clean;
			mp_init_copy(&clean, &c), mp_dr_reduce(&clean, &m, rho), mp_clear(&clean);
		}
	}
	mp_dr_is_modulus(&a), mp_set(&c, 5), mp_dr_is_modulus(&c);
	if (mp_reduce_is_2k(&m))
		mp_reduce_2k_setup(&m, &rho);
	mp_abs(&m, &m), mp_reduce_setup(&c, &m), mp_mul(&a, &a, &d), mp_reduce(&d, &m, &c), mp_reduce_is_2k(&m), mp_dr_setup(&m, &rho);
	mp_neg(&m, &m), mp_invmod(&a, &m, &c), mp_exptmod(&a, &a, &m, &c), mp_zero(&m), mp_gcd(&a, &m, &c), mp_gcd(&m, &a, &c), mp_mod(&a, &m, &c), mp_invmod(&a, &m, &c);
	yes = 0;
	Number(&a, i & 1 ? 10 : 100 + Random(120));
	if (a.used) {
		a.dp[0] |= 1;
		if (i % 3 == 0)
			for (yes = 0; !yes && mp_cmp_d(&a, 2) > 0;) mp_add_d(&a, 2, &a), mp_prime_is_prime(&a, 8, &yes);
		else
			mp_prime_is_prime(&a, 8, &yes), mp_set(&b, 2 + Random(50)), mp_prime_miller_rabin(&a, &b, &yes);
	}
	mp_prime_is_prime(&a, 0, &yes), mp_set(&a, i % 300), mp_prime_is_prime(&a, 5, &yes), mp_set(&b, 1), mp_prime_miller_rabin(&a, &b, &yes);
	mp_clear_multi(&a, &b, &m, &c, &d, (void *)0);
}
static void Large(int i)
{
	mp_int a, b, c, d;
	mp_init_multi(&a, &b, &c, &d, (void *)0);
	Number(&a, i % 3 == 0 ? 12000 : i % 3 == 1 ? 7200 : 2400 + Random(3000)), Number(&b, i % 3 == 0 ? 11500 : i % 3 == 1 ? 7200 : 2400 + Random(3000));
	mp_mul(&a, &b, &c), mp_sqr(&a, &d), mp_div(&c, &b, &d, &a), mp_mulmod(&a, &b, &c, &d);
	Number(&a, 14000 + Random(4000)), Number(&b, 100 + Random(1500)), mp_mul(&a, &b, &c), s_mp_sqr(&b, &d);
	{
		mp_digit rho;
		Number(&b, 7200 + Random(900)), b.dp[0] |= 1, mp_montgomery_setup(&b, &rho), mp_mod(&a, &b, &a), mp_mul(&a, &a, &c), mp_montgomery_reduce(&c, &b, rho);
		mp_reduce_setup(&c, &b), mp_mul(&a, &a, &d), mp_reduce(&d, &b, &c);
	}
	mp_clear_multi(&a, &b, &c, &d, (void *)0);
}
static void Text(int i)
{
	static const char *good[] = {"0", "-1", "123456789012345678901234567890", "DEADBEEF", "xyzXYZ+/", "-zZ/+", "", "12G4", "+5", "~"};
	mp_int a;
	int radix = i % 65 + 1;
	mp_init(&a);
	mp_read_radix(&a, good[i % 10], radix), mp_toradix(&a, text, radix);
	Number(&a, Random(700));
	if (i & 1) mp_neg(&a, &a);
	if (mp_toradix(&a, text, radix) == 0)
		mp_read_radix(&a, text, radix), mp_read_radix(&a, text, 36);
	mp_clear(&a);
}
static void NoRoom(int i)
{
	mp_int a, b, c, m, d;
	mp_init_multi(&a, &b, &c, &m, (void *)0);
	Number(&a, 300 + Random(2000)), Number(&b, 300 + Random(1000)), Number(&m, 200 + Random(300)), m.dp[0] |= i & 1;
	FailAllocation(1 + Random(7));
	switch (i % 24) {
	case 0: mp_mul(&a, &b, &c); break;
	case 1: mp_sqr(&a, &c); break;
	case 2: mp_div(&a, &b, &c, 0); break;
	case 3: mp_exptmod(&a, &b, &m, &c); break;
	case 4: Inverse(&a, &m, &c); break;
	case 5: mp_gcd(&a, &b, &c); break;
	case 6: mp_lcm(&a, &b, &c); break;
	case 7: mp_add(&a, &b, &c); break;
	case 8: mp_init(&d); break;
	case 9: mp_init_copy(&d, &a); break;
	case 10: mp_init_size(&d, 40); break;
	case 11: mp_mulmod(&a, &b, &m, &c); break;
	case 12: mp_mod(&a, &m, &c); break;
	case 13: mp_mul_2d(&a, 100, &c); break;
	case 14: mp_div_d(&a, 7, &c, 0); break;
	case 15: mp_div_3(&a, &c, 0); break;
	case 16: mp_toradix(&a, text, 10); break;
	case 17: { int yes; mp_prime_is_prime(&m, 3, &yes); break; }
	case 18: { mp_int e; mp_init_multi(&d, &e, (void *)0); break; }
	case 19: mp_sqrmod(&a, &m, &c); break;
	case 20: mp_2expt(&c, 3000), mp_lshd(&c, 60); break;
	case 21: mp_div_2(&a, &c), mp_mul_2(&a, &c); break;
	case 22: FailAllocation(0), mp_mod(&a, &m, &a), FailAllocation(1 + Random(4)); if (mp_reduce_setup(&c, &m) == 0) mp_reduce(&a, &m, &c); break;
	case 23: mp_add_d(&a, 5, &c), mp_sub_d(&a, 5, &c); mp_div_2d(&a, 9, &c, &b); break;
	}
	FailAllocation(0);
	mp_clear_multi(&a, &b, &c, &m, (void *)0);
}
__declspec(dllexport) int Work(void)
{
	int i;
	for (i = 0; i < 960; i++) {
		Processor(i);
		if (i % 53 == 0) Large(i / 53);
		if (i % 2 == 0) Arithmetic(i / 2);
		if (i % 4 == 0) Modular(i / 4);
		if (i < 650) Text(i);
		NoRoom(i);
	}
	return i;
}
