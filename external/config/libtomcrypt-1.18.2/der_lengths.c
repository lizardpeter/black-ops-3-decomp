/* libtomcrypt's two DER decoders that take lengths of four bytes, unmodified, behind a check of that length. This repo's
   own. They add the length to a position before comparing it with the input's size, in an unsigned long, which has 32
   bits on Windows: a length near 4 GB wraps past the check, and a key of 100 bytes from another player made
   der_decode_integer read on to the end of memory. */
#define der_decode_integer ltc1182_der_decode_integer
#include "../../libtomcrypt-1.18.2/src/pk/asn1/der/integer/der_decode_integer.c"
#undef der_decode_integer
int der_decode_integer(const unsigned char *in, unsigned long inlen, void *num);
#define der_decode_sequence_ex ltc1182_der_decode_sequence_ex
#include "../../libtomcrypt-1.18.2/src/pk/asn1/der/sequence/der_decode_sequence_ex.c"
#undef der_decode_sequence_ex

int der_decode_sequence_ex(const unsigned char *in, unsigned long inlen, ltc_asn1_list *list, unsigned long outlen, int ordered);

static int LengthFits(const unsigned char *in, unsigned long size)
{
	unsigned long length = 0, i;
	if (!in || size < 6 || in[1] != 0x84)
		return 1; /* shorter lengths can't wrap */
	for (i = 2; i < 6; ++i)
		length = length << 8 | in[i];
	return length <= size;
}

int der_decode_integer(const unsigned char *in, unsigned long inlen, void *num)
{
	return LengthFits(in, inlen) ? ltc1182_der_decode_integer(in, inlen, num) : CRYPT_INVALID_PACKET;
}

int der_decode_sequence_ex(const unsigned char *in, unsigned long inlen, ltc_asn1_list *list, unsigned long outlen, int ordered)
{
	return LengthFits(in, inlen) ? ltc1182_der_decode_sequence_ex(in, inlen, list, outlen, ordered) : CRYPT_INVALID_PACKET;
}
