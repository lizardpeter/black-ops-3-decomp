/* libtommath's source of random bytes (in place of its bn_s_mp_rand_platform.c, which wants the old CryptoAPI): the
   system's generator, through bcrypt.dll, which the exe uses already. */
#include <tommath_private.h>
#include <stddef.h>

/* the same as 0.39's in the exe, which counts the bits of numbers made here (libtom_t7.c) */
_Static_assert(sizeof(mp_digit) == 4 && MP_DIGIT_BIT == 28 && offsetof(mp_int, dp) == 16, "mp_int");

long __stdcall BCryptGenRandom(void *algorithm, unsigned char *out, unsigned long size,
                               unsigned long flags);

mp_err s_mp_rand_platform(void *out, size_t size)
{
	return BCryptGenRandom(0, (unsigned char *)out, (unsigned long)size, 2 /* the system's preferred */) >= 0 ? MP_OKAY
	                                                                                                       : MP_ERR;
}
