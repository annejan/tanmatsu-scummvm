// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Neverhood's pictures and animations are packed with PKWARE's "implode"
// (DCL). ScummVM's decompressor takes the codes bit by bit, with several
// function calls for each bit, and writes each byte through a stream. The
// animation for the first step of a walk is 940 KB packed, each room loads it
// again, and the game stands still for as long as that takes. This one finds a code in a table and copies from
// what it wrote before. It only knows the binary mode, the only one in the
// game's files. For anything else, and for data that is not right, it returns
// false: ScummVM's own then does the work and gives the message.
//
// CMakeLists.txt puts this file in front of BlbArchive::load().

// For the next eight bits of the input: the symbol, and in the low four bits
// the length of its code. The codes go up in length with the number of the
// symbol, their first bit is the highest, and all bits are inverted.
static void implodeTable(uint16 *table, const byte *counts) {
	for (int bits = 0; bits < 256; bits++) {
		int code = 0, first = 0, symbol = 0;
		table[bits] = 0;
		for (int len = 1; len <= 8; len++) {
			code |= ((bits >> (len - 1)) & 1) ^ 1;
			if (code - first < counts[len]) {
				table[bits] = (symbol + code - first) << 4 | len;
				break;
			}
			symbol += counts[len];
			first = (first + counts[len]) << 1;
			code <<= 1;
		}
	}
}

static bool explodeBinary(const byte *src, uint32 packed, byte *dest, uint32 size) {
	// How many codes there are of each length.
	static const byte lengthCounts[9] = {0, 0, 1, 3, 3, 4, 3, 2, 0};
	static const byte distanceCounts[9] = {0, 0, 1, 0, 2, 4, 15, 26, 16};
	static const uint16 lengthBase[16] = {3, 2, 4, 5, 6, 7, 8, 9, 10, 12, 16, 24, 40, 72, 136, 264};
	uint16 lengths[256], distances[256];

	if (packed < 2 || src[0] != 0 || src[1] < 4 || src[1] > 6)
		return false;
	const int lowBits = src[1];
	implodeTable(lengths, lengthCounts);
	implodeTable(distances, distanceCounts);

	const byte *const srcEnd = src + packed;
	const byte *const destStart = dest;
	byte *const destEnd = dest + size;
	uint32 bits = 0;
	int have = 0;
	src += 2;

	while (dest < destEnd) {
		// At most 1 + 7 + 8 bits before the next refill. Behind the end come
		// zeros, and "have" goes below zero when the data needed them.
		while (have <= 24) {
			if (src < srcEnd)
				bits |= (uint32)*src++ << have;
			else if (++src > srcEnd + 4)
				return false;
			have += 8;
		}
		if (!(bits & 1)) {
			*dest++ = (byte)(bits >> 1);
			bits >>= 9;
			have -= 9;
			continue;
		}
		bits >>= 1;

		int code = lengths[bits & 0xFF];
		bits >>= code & 15;
		have -= 1 + (code & 15);
		code >>= 4;
		uint32 length = lengthBase[code];
		if (code > 7) {
			length += bits & ((1 << (code - 7)) - 1);
			bits >>= code - 7;
			have -= code - 7;
		}
		if (length == 519)
			return false; // the end, too early

		while (have <= 24) {
			if (src < srcEnd)
				bits |= (uint32)*src++ << have;
			else if (++src > srcEnd + 4)
				return false;
			have += 8;
		}
		code = distances[bits & 0xFF];
		bits >>= code & 15;
		have -= code & 15;
		const int low = length == 2 ? 2 : lowBits;
		const uint32 distance = ((uint32)(code >> 4) << low | (bits & ((1 << low) - 1))) + 1;
		bits >>= low;
		have -= low;

		if (distance > (uint32)(dest - destStart) || length > (uint32)(destEnd - dest))
			return false;
		// Byte by byte: the source may run into what this copy writes.
		for (const byte *from = dest - distance; length; length--)
			*dest++ = *from++;
	}
	return true;
}
