// Host-side driver for the local service's fast file of the day (enhanced/offline/demonware_fastfile.cpp), built by
// tests/direct/demonware_fastfile.py, which checks what this writes. SHA-1 and randomness come from OpenSSL here; in
// the service they are CNG's.
#include <cstdio>
#include <cstring>
#include <ctime>
#include <openssl/rand.h>
#include <openssl/sha.h>
#include "../../enhanced/offline/demonware_local.h"

namespace LocalDemonware
{
void Log(const char *, const char *, const char *) {}
void LogNumber(const char *, u64) {}
void Copy(void *d, const void *s, u32 n) { memcpy(d, s, n); }
bool Equal(const void *a, const void *b, u32 n) { return !memcmp(a, b, n); }
bool Random(u8 *out, u32 size) { return RAND_bytes(out, (int)size) == 1; }
u32 Now() { return (u32)time(nullptr); }
bool Crypto::Sha1(const u8 *data, u32 size, u8 out[20]) { SHA1(data, size, out); return true; }
} // namespace LocalDemonware

extern "C" int T7LocalSignatureIssued(const unsigned char *, unsigned int, const unsigned char *, unsigned int);

int main(int, char **argv)
{
	using namespace LocalDemonware;
	const u8 *data, *again;
	u32 size, size2;
	if (FastFileOfTheDay("playlists_tu32.gz", &data, &size) || FastFileOfTheDay("../en_core_ffotd_tu32_593.ff", &data, &size))
		return printf("FAIL: not a fast file of the day\n"), 1;
	if (!FastFileOfTheDay("en_core_ffotd_tu32_593.ff", &data, &size)) return printf("FAIL: no file\n"), 1;
	if (!FastFileOfTheDay("en_core_ffotd_tu32_593.ff", &again, &size2) || again != data || size2 != size)
		return printf("FAIL: made twice\n"), 1;
	FILE *f = fopen(argv[1], "wb");
	fwrite(data, 1, size, f);
	fclose(f);
	printf("written\n");
	fflush(stdout);
	// the checksum buffer, computed from the file by the Python side as the loader computes it
	static unsigned char buffer[16000];
	if (fread(buffer, 1, sizeof buffer, stdin) != sizeof buffer) return printf("FAIL: no buffer\n"), 1;
	unsigned char signature[256];
	memcpy(signature, data + 0x138, 256);
	int good = T7LocalSignatureIssued(signature, 256, buffer, 16000);
	buffer[100] ^= 1;
	int changedData = T7LocalSignatureIssued(signature, 256, buffer, 16000);
	buffer[100] ^= 1;
	signature[0] ^= 1;
	int changedSignature = T7LocalSignatureIssued(signature, 256, buffer, 16000);
	signature[0] ^= 1;
	int shorter = T7LocalSignatureIssued(signature, 255, buffer, 16000) || T7LocalSignatureIssued(signature, 256, buffer, 15999);
	printf("%d %d %d %d\n", good, changedData, changedSignature, shorter);
	return 0;
}
