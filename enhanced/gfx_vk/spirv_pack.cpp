// Packing SPIR-V (spirv_pack.h), in two steps that each undo exactly:
//
// 1. Words to bytes. SPIR-V spends four bytes on everything, and nearly everything in it is an identifier made a moment ago.
//    An instruction's first word (its length and operation) becomes the number it has in a list of those seen so far. The
//    identifier it makes is written as the distance from the last one made, other words as the distance back from it when
//    that is under 64, and as themselves when not.
// 2. Repeats. What is left repeats a lot (the same operations on other registers now look the same), so runs seen before
//    are written as a length and a distance, in the manner of LZ4.
//
// Which operations make an identifier only decides how small it gets: both sides use the same table.
#include <string.h>

#include "spirv_pack.h"
#include "vk_platform.h"

enum
{
	SPIRV_HEADER = 5,
	FIRST_WORDS = 255,             // in the list; this number itself says that a new one follows
	HASH_BITS = 15,
	SLACK = 32,                    // room behind a buffer, so that short copies and reads need no exact end
	WORD_BYTES = 6,                // the most one word takes after the first step
};

// A copy of a size known here, as a load and a store: the game's build has -fno-builtin, where memcpy itself is always a call.
template <u32 Size>
static inline void Copy(void *to, const void *from)
{
	__builtin_memcpy(to, from, Size);
}

// Operations whose second word is a type and third the identifier they make.
struct MakesId
{
	bool value[256];
	constexpr MakesId() : value()
	{
		const u8 ranges[][2] = {{1, 1}, {12, 12}, {41, 46}, {48, 52}, {54, 55}, {57, 57}, {59, 61}, {65, 70}, {77, 84}, {86, 98},
			{100, 107}, {109, 124}, {126, 152}, {154, 191}, {194, 205}, {207, 215}, {227, 227}, {229, 242}, {245, 245}};
		for (const auto &range : ranges)
			for (u32 i = range[0]; i <= range[1]; i++)
				value[i] = true;
	}
};
static constexpr MakesId s_makesId;

static inline bool HasResult(u32 first)
{
	const u32 operation = first & 0xFFFF;
	return operation < 256 && s_makesId.value[operation] && (first >> 16) >= 3;
}

static inline u8 *Put(u8 *out, u32 value)
{
	for (; value > 127; value >>= 7)
		*out++ = (u8)(value | 128);
	*out++ = (u8)value;
	return out;
}

// Reads at most five bytes.
static inline const u8 *Take(const u8 *in, u32 *value)
{
	u32 result = *in & 127;
	for (u32 shift = 7; (*in++ & 128) && shift < 35; shift += 7)
		result |= (u32)(*in & 127) << shift;
	*value = result;
	return in;
}

u64 Spirv_PackBound(u32 wordCount)
{
	const u64 bytes = (u64)wordCount * WORD_BYTES;
	return bytes + bytes / 64 + 64;  // a run without repeats costs a few bytes for its length
}

// ---- the first step ------------------------------------------------------------------------------------------
static u32 WordsToBytes(const u32 *words, u32 count, u8 *out)
{
	const u8 *start = out;
	u32 known[FIRST_WORDS], knownCount = 0, last = 0;
	for (u32 i = 0; i < SPIRV_HEADER; i++)
		out = Put(out, words[i]);
	for (u32 i = SPIRV_HEADER; i < count;)
	{
		const u32 first = words[i], length = first >> 16;
		if (!length || length > count - i)
			return 0;
		u32 index = 0;
		while (index < knownCount && known[index] != first)
			index++;
		if (index == knownCount)
		{
			*out++ = FIRST_WORDS;
			out = Put(out, first);
			if (knownCount < FIRST_WORDS)
				known[knownCount++] = first;
		}
		else
			*out++ = (u8)index;
		u32 at = 1;
		if (HasResult(first))
		{
			out = Put(out, words[i + 1]);
			const u32 step = words[i + 2] - last - 1;
			out = Put(out, step << 1 ^ (u32)-(int)(step >> 31));
			last = words[i + 2];
			at = 3;
		}
		for (; at < length; at++)
		{
			const u32 word = words[i + at], back = last - word;
			if (back < 64)
				*out++ = (u8)(back << 1);
			else if (word < 64)
				*out++ = (u8)(word << 1 | 1);
			else
			{
				*out++ = (u8)(word << 1 | 129);
				out = Put(out, word >> 6);
			}
		}
		i += length;
	}
	return (u32)(out - start);
}

// `in` has SLACK bytes behind its end.
static bool BytesToWords(const u8 *in, u32 size, u32 *words, u32 count)
{
	const u8 *end = in + size;
	u32 known[FIRST_WORDS], knownCount = 0, last = 0;
	for (u32 i = 0; i < SPIRV_HEADER; i++)
	{
		if (in >= end)
			return false;
		in = Take(in, &words[i]);
	}
	for (u32 i = SPIRV_HEADER; i < count;)
	{
		if (in >= end)
			return false;
		const u32 index = *in++;
		u32 first;
		if (index < knownCount)
			first = known[index];
		else
		{
			if (index != FIRST_WORDS)
				return false;
			in = Take(in, &first);
			if (knownCount < FIRST_WORDS)
				known[knownCount++] = first;
		}
		const u32 length = first >> 16;
		if (!length || length > count - i)
			return false;
		u32 *to = &words[i], *const toEnd = to + length;
		*to++ = first;
		if (HasResult(first))
		{
			if (in >= end)
				return false;
			in = Take(in, to++);
			u32 step;
			in = Take(in, &step);
			last += (step >> 1 ^ (u32)-(int)(step & 1)) + 1;
			*to++ = last;
		}
		while (to < toEnd)
		{
			if (in >= end)
				return false;
			const u32 byte = *in++;
			if (!(byte & 1))
				*to++ = last - (byte >> 1);
			else if (byte < 128)
				*to++ = byte >> 1;
			else
			{
				u32 high;
				in = Take(in, &high);
				*to++ = high << 6 | (byte >> 1 & 63);
			}
		}
		i += length;
	}
	return in == end;
}

// ---- the second step -----------------------------------------------------------------------------------------
static inline u32 Read32(const u8 *at)
{
	u32 value;
	Copy<4>(&value, at);
	return value;
}

// One run: bytes as they are, then a repeat of four bytes or more. The last run has no repeat.
static u8 *PutRun(u8 *out, const u8 *plain, u32 plainCount, u32 repeat, u32 distance)
{
	const u32 more = repeat ? repeat - 4 : 0;
	*out++ = (u8)((plainCount < 15 ? plainCount : 15) << 4 | (more < 15 ? more : 15));
	if (plainCount >= 15)
		out = Put(out, plainCount - 15);
	memcpy(out, plain, plainCount);
	out += plainCount;
	if (repeat)
	{
		if (more >= 15)
			out = Put(out, more - 15);
		out = Put(out, distance);
	}
	return out;
}

static u32 PackRepeats(const u8 *in, u32 size, u8 *out, u32 *seen)
{
	const u8 *start = out;
	memset(seen, 0, sizeof(u32) << HASH_BITS);  // places are kept one higher: 0 is none
	u32 at = 0, plain = 0;
	while (size >= 4 && at <= size - 4)
	{
		const u32 four = Read32(in + at), slot = four * 2654435761u >> (32 - HASH_BITS);
		u32 from = seen[slot];
		seen[slot] = at + 1;
		if (!from || Read32(in + from - 1) != four)
		{
			at++;
			continue;
		}
		from--;
		u32 repeat = 4;
		while (at + repeat < size && in[from + repeat] == in[at + repeat])
			repeat++;
		while (at > plain && from && in[from - 1] == in[at - 1])
			at--, from--, repeat++;
		out = PutRun(out, in + plain, at - plain, repeat, at - from);
		at += repeat;
		plain = at;
	}
	return (u32)(PutRun(out, in + plain, size - plain, 0, 0) - start);
}

// `out` has SLACK bytes behind its end.
static bool UnpackRepeats(const u8 *in, u32 size, u8 *out, u32 outSize)
{
	const u8 *const inEnd = in + size;
	u8 *const start = out, *const outEnd = out + outSize;
	for (;;)
	{
		// Near the end every byte read is looked at first; a run's numbers take at most sixteen.
		u8 tail[SLACK] = {};
		const u8 *numbers = in;
		const bool nearEnd = inEnd - in < 16;
		if (in >= inEnd)
			return false;
		if (nearEnd)
		{
			memcpy(tail, in, (size_t)(inEnd - in));
			numbers = tail;
		}
		const u8 *read = numbers;
		const u32 token = *read++;
		u32 plain = token >> 4, repeat = token & 15;
		if (plain == 15)
		{
			read = Take(read, &plain);
			if (plain > outSize)
				return false;
			plain += 15;
		}
		if (read - numbers > inEnd - in)
			return false;
		in += read - numbers;
		if (plain > (u64)(inEnd - in) || plain > (u64)(outEnd - out))
			return false;
		if (plain <= 16 && inEnd - in >= 16)
			Copy<16>(out, in);
		else
			memcpy(out, in, plain);
		in += plain;
		out += plain;
		if (out == outEnd)
			return in == inEnd && !repeat;
		if (inEnd - in < 16)
		{
			memset(tail, 0, sizeof(tail));
			memcpy(tail, in, (size_t)(inEnd - in));
			numbers = tail;
		}
		else
			numbers = in;
		read = numbers;
		if (repeat == 15)
		{
			read = Take(read, &repeat);
			if (repeat > outSize)
				return false;
			repeat += 15;
		}
		repeat += 4;
		u32 distance;
		read = Take(read, &distance);
		if (read - numbers > inEnd - in)
			return false;
		in += read - numbers;
		if (!distance || distance > (u64)(out - start) || repeat > (u64)(outEnd - out))
			return false;
		const u8 *from = out - distance;
		if (distance >= 16)
		{
			// sixteen at a time, up to fifteen past the repeat's end: into what comes next, or the slack
			for (u32 done = 0; done < repeat; done += 16)
				Copy<16>(out + done, from + done);
			out += repeat;
		}
		else
			for (u8 *const to = out + repeat; out < to;)
				*out++ = *from++;
	}
}

// ---- both ----------------------------------------------------------------------------------------------------
u32 Spirv_Pack(const u32 *words, u32 wordCount, u8 *out)
{
	if (wordCount < SPIRV_HEADER || wordCount > SPIRV_PACK_WORDS)
		return 0;
	u32 *seen = (u32 *)GfxVkPlatform_Alloc((sizeof(u32) << HASH_BITS) + (u64)wordCount * WORD_BYTES);
	if (!seen)
		return 0;
	u8 *bytes = (u8 *)(seen + (1 << HASH_BITS));
	const u32 size = WordsToBytes(words, wordCount, bytes);
	u32 packed = 0;
	if (size)
	{
		packed = (u32)(Put(out, size) - out);
		packed += PackRepeats(bytes, size, out + packed, seen);
	}
	GfxVkPlatform_Free(seen);
	return packed;
}

bool Spirv_Unpack(const u8 *packed, u32 size, u32 *words, u32 wordCount)
{
	if (size < 2 + SPIRV_HEADER || wordCount < SPIRV_HEADER || wordCount > SPIRV_PACK_WORDS)
		return false;
	u32 byteCount;
	const u32 used = (u32)(Take(packed, &byteCount) - packed);
	if (!byteCount || byteCount > wordCount * WORD_BYTES)
		return false;
	u8 *bytes = (u8 *)GfxVkPlatform_Realloc(nullptr, (u64)byteCount + SLACK);
	if (!bytes)
		return false;
	memset(bytes + byteCount, 0, SLACK);
	const bool ok = UnpackRepeats(packed + used, size - used, bytes, byteCount) && BytesToWords(bytes, byteCount, words, wordCount);
	GfxVkPlatform_Free(bytes);
	return ok;
}

u64 Spirv_Checksum(const void *data, u64 size, u64 from)
{
	const u8 *bytes = (const u8 *)data;
	u64 sum = from ^ size * 0x9E3779B97F4A7C15ull;
	// each step can be undone, so one word that differs always gives another sum
	for (; size >= 8; size -= 8, bytes += 8)
	{
		u64 word;
		Copy<8>(&word, bytes);
		sum = (sum ^ word) * 0xFF51AFD7ED558CCDull;
		sum ^= sum >> 32;
	}
	u64 rest = 0;
	memcpy(&rest, bytes, (size_t)size);
	sum = (sum ^ rest) * 0xC4CEB9FE1A85EC53ull;
	return sum ^ sum >> 29;
}
