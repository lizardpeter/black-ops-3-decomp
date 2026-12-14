// The local Demonware service's fast file of the day (docs/demonware.md, "The fast file of the day").
//
// The front end asks for the publisher file "<language>_core_ffotd_tu32_593.ff" and loads it from memory as a zone
// (141FBB4E0, flag 0x2000); only once that zone has loaded is it validated (LiveStorage_ValidateFFOTD, the online
// check's J), and QoS (Q) waits on that. The service has no patch to give, so it gives the smallest fast file the
// loader takes: a zone with no assets.
//
// The format, as the Store build reads it (its header check 1414A2CA0, loader 1414A2FF0) and the PS4 beta names it
// (XFile, DB_LoadXFile, AdvanceRead, DB_DecompressIOStream; analysis/PS4_Beta_Release):
// - a 0x248-byte XFile header: "TAff0000", version 0x251, server 0, compression 1 (zlib), platform 0 (PC),
//   encrypted 0, timestamp, changelist, archiveChecksum[4] (one of the 13 the exe permits: the shipped files'),
//   builder[32], metaVersion, mergeFastfile[64], size (the zone stream's length), externalSize, memMappedOffset,
//   blockSize[10], fastfileName[64], signature[256], aesIV[16];
// - blocks: a 16-byte header (compressed size, decompressed size, size aligned to 4, file offset) then the zlib
//   data; a block of size 0 ends the stream. The loader reads four block headers to start, one per decompression
//   stream, so the file ends with zero padding as the shipped files do (100 bytes);
// - the zone stream: an XAssetList (string count and pointer, depend count and pointer, asset count and pointer:
//   0x30 bytes), all zero: no strings, no assets.
// Three data blocks, as the shipped en_core_frontend_patch.ff has, so each decompression stream but the last gets
// one and the terminator lands as it does there.
//
// The signature: the loader (1414A1280) checks an RSA-PSS signature (SHA-256, salt 8) made with Activision's key
// over a 16000-byte checksum buffer: the expected file name's characters, each repeated four times, cycled, then for
// each compressed block, in order, its SHA-1 XORed in at ((stream + 4 * n) % 800) * 20, the block's stream being
// its index % 4 and n counting that stream's blocks from 1. (This model verifies the shipped fast files with the key
// in the exe.) This service can't sign with Activision's key; it puts a random token where the signature goes and
// remembers it with the checksum buffer it computed. The enhanced rsa_verify_hash (P0056) asks
// T7LocalSignatureIssued, which accepts exactly that token over exactly that buffer, made in this process.
#include "demonware_local.h"

#define T7_EXPORT extern "C" __declspec(dllexport)
using namespace LocalDemonware;

namespace
{
constexpr u32 headerSize = 0x248;
constexpr u32 checksumSize = 16000;
constexpr u32 zoneSize = 0x30;            // the XAssetList
constexpr u32 blockCount = 3;
constexpr u32 blockData = zoneSize / blockCount;
constexpr u32 padding = 100;
constexpr u32 blockStored = 2 + 5 + blockData + 4; // zlib header, one final stored block, Adler-32
constexpr u32 blockAligned = (blockStored + 3) & ~3u;
constexpr u32 fileSize = headerSize + blockCount * (16 + blockAligned) + padding;
// The shipped files' archive checksum and changelist (zone/*.ff of this build).
constexpr u8 archiveChecksum[16] = {0x19, 0xa6, 0x8e, 0xf5, 0xca, 0x52, 0x60, 0x3d,
                                    0xb7, 0x57, 0x12, 0x97, 0xa7, 0x8e, 0x6b, 0xe3};
constexpr u32 changelist = 0x012C661A;

struct Issued
{
	bool made;
	u8 signature[256];
	u8 checksums[checksumSize];
	u8 file[fileSize];
};
Issued issued;

u32 gate;
void Lock() { while (__atomic_exchange_n(&gate, 1u, __ATOMIC_ACQUIRE)) {} }
void Unlock() { __atomic_store_n(&gate, 0u, __ATOMIC_RELEASE); }

void Put32(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24); }
void Put64(u8 *p, u64 v) { Put32(p, (u32)v); Put32(p + 4, (u32)(v >> 32)); }

u32 Length(const char *s) { u32 n = 0; while (s[n]) ++n; return n; }

// "<anything>ffotd_tu32_593.ff", short enough for the header's 64-byte name with ".ff" dropped.
bool FastFileOfTheDayName(const char *name)
{
	static const char suffix[] = "ffotd_tu32_593.ff";
	u32 n = Length(name), s = sizeof(suffix) - 1;
	if (n < s || n - 3 >= 64) return false;
	for (u32 i = 0; i < n; ++i)
		if (name[i] == '/' || name[i] == '\\') return false;
	return Equal(name + n - s, suffix, s);
}

bool Make(const char *name)
{
	u8 *f = issued.file;
	for (u32 i = 0; i < fileSize; ++i) f[i] = 0;
	const u32 nameLength = Length(name) - 3; // without ".ff": the zone name, and the name the loader expects
	Copy(f, "TAff0000", 8);
	Put32(f + 0x08, 0x251);
	f[0x0D] = 1; // zlib
	Put64(f + 0x10, Now());
	Put32(f + 0x18, changelist);
	Copy(f + 0x1C, archiveChecksum, 16);
	Copy(f + 0x2C, "T7LOCAL", 7);
	Put64(f + 0x90, zoneSize);
	Put64(f + 0xA8, zoneSize); // blockSize[0], the temp block the asset list loads into
	Copy(f + 0xF8, name, nameLength);
	if (!Random(issued.signature, sizeof(issued.signature))) return false;
	Copy(f + 0x138, issued.signature, sizeof(issued.signature));

	// the checksum buffer: the name, each character four times, cycled
	for (u32 i = 0, c = 0; i < checksumSize; i += 4) {
		if (c >= nameLength) c = 0;
		const u8 ch = (u8)name[c++];
		issued.checksums[i] = issued.checksums[i + 1] = issued.checksums[i + 2] = issued.checksums[i + 3] = ch;
	}

	// the zone stream (all zero: an empty XAssetList) in three zlib-stored blocks
	u32 offset = headerSize;
	u32 counts[4] = {1, 1, 1, 1};
	for (u32 b = 0; b < blockCount; ++b) {
		u8 *h = f + offset, *z = h + 16;
		Put32(h, blockStored);
		Put32(h + 4, blockData);
		Put32(h + 8, blockAligned);
		Put32(h + 12, offset);
		z[0] = 0x78; z[1] = 0x01; z[2] = 0x01; // zlib, one final stored block
		z[3] = (u8)blockData; z[4] = 0; z[5] = (u8)~blockData; z[6] = 0xFF;
		// data: blockData zero bytes; Adler-32 of zeros is (n << 16) | 1
		const u32 adler = blockData << 16 | 1;
		u8 *a = z + 7 + blockData;
		a[0] = (u8)(adler >> 24); a[1] = (u8)(adler >> 16); a[2] = (u8)(adler >> 8); a[3] = (u8)adler;
		u8 sha[20];
		if (!Crypto::Sha1(z, blockStored, sha)) return false;
		const u32 stream = b % 4;
		u8 *slot = issued.checksums + ((stream + 4 * counts[stream]++) % 800) * 20;
		for (u32 i = 0; i < 20; ++i) slot[i] ^= sha[i];
		offset += 16 + blockAligned;
	}
	issued.made = true;
	return true;
}
} // namespace

// The fast file of the day for this publisher file name, or false if it isn't one. Made once per process: the
// front end asks again on a retry, and the signature it was issued with stays the one T7LocalSignatureIssued knows.
bool LocalDemonware::FastFileOfTheDay(const char *name, const u8 **data, u32 *size)
{
	if (!name || !FastFileOfTheDayName(name)) return false;
	Lock();
	bool ok = issued.made && Equal(issued.file + 0xF8, name, Length(name) - 3) && !issued.file[0xF8 + Length(name) - 3];
	if (!ok) ok = Make(name);
	Unlock();
	if (!ok) return false;
	*data = issued.file;
	*size = fileSize;
	Log("fast file of the day: ", name);
	return true;
}

// For the enhanced rsa_verify_hash (P0056): true only for the signature token this service put in the fast file of
// the day, over exactly the checksum buffer of that file.
T7_EXPORT int T7LocalSignatureIssued(const unsigned char *signature, unsigned int signatureSize,
                                     const unsigned char *data, unsigned int size)
{
	Lock();
	int ok = issued.made && signature && data && signatureSize == sizeof(issued.signature) && size == checksumSize &&
	         Equal(signature, issued.signature, signatureSize) && Equal(data, issued.checksums, size);
	Unlock();
	if (ok) Log("fast file of the day: signature accepted");
	return ok;
}
