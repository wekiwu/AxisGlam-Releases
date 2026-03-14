// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pdf_import.h"

#include <QtCore/QByteArray>
#include <QtCore/QString>
#include <QtCore/QVector>
#include <QtCore/QStack>
#include <QtCore/QtEndian>
#include <QtCore/QCryptographicHash>
#include <QtGui/QPainterPath>
#include <QtGui/QColor>
#include <QtGui/QTransform>

#include <QtCore/QRectF>

#include <array>
#include <cmath>
#include <cstring>

namespace laserapp {

// ===========================================================================
// AES-128 decrypt (self-contained, no external dependency)
// ===========================================================================

static const uint8_t kSbox[256] = {
	0x63,0x7c,0x77,0x7b,0xf2,0x6b,0x6f,0xc5,0x30,0x01,0x67,0x2b,0xfe,0xd7,0xab,0x76,
	0xca,0x82,0xc9,0x7d,0xfa,0x59,0x47,0xf0,0xad,0xd4,0xa2,0xaf,0x9c,0xa4,0x72,0xc0,
	0xb7,0xfd,0x93,0x26,0x36,0x3f,0xf7,0xcc,0x34,0xa5,0xe5,0xf1,0x71,0xd8,0x31,0x15,
	0x04,0xc7,0x23,0xc3,0x18,0x96,0x05,0x9a,0x07,0x12,0x80,0xe2,0xeb,0x27,0xb2,0x75,
	0x09,0x83,0x2c,0x1a,0x1b,0x6e,0x5a,0xa0,0x52,0x3b,0xd6,0xb3,0x29,0xe3,0x2f,0x84,
	0x53,0xd1,0x00,0xed,0x20,0xfc,0xb1,0x5b,0x6a,0xcb,0xbe,0x39,0x4a,0x4c,0x58,0xcf,
	0xd0,0xef,0xaa,0xfb,0x43,0x4d,0x33,0x85,0x45,0xf9,0x02,0x7f,0x50,0x3c,0x9f,0xa8,
	0x51,0xa3,0x40,0x8f,0x92,0x9d,0x38,0xf5,0xbc,0xb6,0xda,0x21,0x10,0xff,0xf3,0xd2,
	0xcd,0x0c,0x13,0xec,0x5f,0x97,0x44,0x17,0xc4,0xa7,0x7e,0x3d,0x64,0x5d,0x19,0x73,
	0x60,0x81,0x4f,0xdc,0x22,0x2a,0x90,0x88,0x46,0xee,0xb8,0x14,0xde,0x5e,0x0b,0xdb,
	0xe0,0x32,0x3a,0x0a,0x49,0x06,0x24,0x5c,0xc2,0xd3,0xac,0x62,0x91,0x95,0xe4,0x79,
	0xe7,0xc8,0x37,0x6d,0x8d,0xd5,0x4e,0xa9,0x6c,0x56,0xf4,0xea,0x65,0x7a,0xae,0x08,
	0xba,0x78,0x25,0x2e,0x1c,0xa6,0xb4,0xc6,0xe8,0xdd,0x74,0x1f,0x4b,0xbd,0x8b,0x8a,
	0x70,0x3e,0xb5,0x66,0x48,0x03,0xf6,0x0e,0x61,0x35,0x57,0xb9,0x86,0xc1,0x1d,0x9e,
	0xe1,0xf8,0x98,0x11,0x69,0xd9,0x8e,0x94,0x9b,0x1e,0x87,0xe9,0xce,0x55,0x28,0xdf,
	0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16
};

static const uint8_t kInvSbox[256] = {
	0x52,0x09,0x6a,0xd5,0x30,0x36,0xa5,0x38,0xbf,0x40,0xa3,0x9e,0x81,0xf3,0xd7,0xfb,
	0x7c,0xe3,0x39,0x82,0x9b,0x2f,0xff,0x87,0x34,0x8e,0x43,0x44,0xc4,0xde,0xe9,0xcb,
	0x54,0x7b,0x94,0x32,0xa6,0xc2,0x23,0x3d,0xee,0x4c,0x95,0x0b,0x42,0xfa,0xc3,0x4e,
	0x08,0x2e,0xa1,0x66,0x28,0xd9,0x24,0xb2,0x76,0x5b,0xa2,0x49,0x6d,0x8b,0xd1,0x25,
	0x72,0xf8,0xf6,0x64,0x86,0x68,0x98,0x16,0xd4,0xa4,0x5c,0xcc,0x5d,0x65,0xb6,0x92,
	0x6c,0x70,0x48,0x50,0xfd,0xed,0xb9,0xda,0x5e,0x15,0x46,0x57,0xa7,0x8d,0x9d,0x84,
	0x90,0xd8,0xab,0x00,0x8c,0xbc,0xd3,0x0a,0xf7,0xe4,0x58,0x05,0xb8,0xb3,0x45,0x06,
	0xd0,0x2c,0x1e,0x8f,0xca,0x3f,0x0f,0x02,0xc1,0xaf,0xbd,0x03,0x01,0x13,0x8a,0x6b,
	0x3a,0x91,0x11,0x41,0x4f,0x67,0xdc,0xea,0x97,0xf2,0xcf,0xce,0xf0,0xb4,0xe6,0x73,
	0x96,0xac,0x74,0x22,0xe7,0xad,0x35,0x85,0xe2,0xf9,0x37,0xe8,0x1c,0x75,0xdf,0x6e,
	0x47,0xf1,0x1a,0x71,0x1d,0x29,0xc5,0x89,0x6f,0xb7,0x62,0x0e,0xaa,0x18,0xbe,0x1b,
	0xfc,0x56,0x3e,0x4b,0xc6,0xd2,0x79,0x20,0x9a,0xdb,0xc0,0xfe,0x78,0xcd,0x5a,0xf4,
	0x1f,0xdd,0xa8,0x33,0x88,0x07,0xc7,0x31,0xb1,0x12,0x10,0x59,0x27,0x80,0xec,0x5f,
	0x60,0x51,0x7f,0xa9,0x19,0xb5,0x4a,0x0d,0x2d,0xe5,0x7a,0x9f,0x93,0xc9,0x9c,0xef,
	0xa0,0xe0,0x3b,0x4d,0xae,0x2a,0xf5,0xb0,0xc8,0xeb,0xbb,0x3c,0x83,0x53,0x99,0x61,
	0x17,0x2b,0x04,0x7e,0xba,0x77,0xd6,0x26,0xe1,0x69,0x14,0x63,0x55,0x21,0x0c,0x7d
};

static uint8_t aesXtime(uint8_t x) {
	return static_cast<uint8_t>((x << 1) ^ ((x & 0x80) ? 0x1b : 0x00));
}

static uint8_t aesMul(uint8_t a, uint8_t b) {
	uint8_t p = 0;
	for (int i = 0; i < 8; ++i) {
		if (b & 1) p ^= a;
		const bool hi = (a & 0x80) != 0;
		a <<= 1;
		if (hi) a ^= 0x1b;
		b >>= 1;
	}
	return p;
}

static uint32_t aesSubWord(uint32_t w) {
	return (uint32_t(kSbox[(w >> 24) & 0xff]) << 24) |
		   (uint32_t(kSbox[(w >> 16) & 0xff]) << 16) |
		   (uint32_t(kSbox[(w >>  8) & 0xff]) <<  8) |
		   (uint32_t(kSbox[ w        & 0xff]));
}

static void aes128KeyExpand(const uint8_t key[16], uint32_t rk[44]) {
	for (int i = 0; i < 4; ++i) {
		rk[i] = (uint32_t(key[4*i]) << 24) | (uint32_t(key[4*i+1]) << 16) |
				(uint32_t(key[4*i+2]) << 8)  |  uint32_t(key[4*i+3]);
	}
	uint32_t rcon = 0x01000000;
	for (int i = 4; i < 44; ++i) {
		uint32_t temp = rk[i - 1];
		if ((i % 4) == 0) {
			temp = (temp << 8) | (temp >> 24); // RotWord
			temp = aesSubWord(temp) ^ rcon;
			uint8_t rc = static_cast<uint8_t>(rcon >> 24);
			rc = aesXtime(rc);
			rcon = uint32_t(rc) << 24;
		}
		rk[i] = rk[i - 4] ^ temp;
	}
}

// AES-128 decrypt a single 16-byte block (FIPS 197 inverse cipher)
static void aes128DecryptBlock(const uint32_t rk[44], const uint8_t in[16], uint8_t out[16]) {
	uint8_t s[16];
	std::memcpy(s, in, 16);

	// AddRoundKey(10)
	for (int c = 0; c < 4; ++c) {
		const uint32_t w = rk[40 + c];
		s[4*c + 0] ^= static_cast<uint8_t>(w >> 24);
		s[4*c + 1] ^= static_cast<uint8_t>(w >> 16);
		s[4*c + 2] ^= static_cast<uint8_t>(w >>  8);
		s[4*c + 3] ^= static_cast<uint8_t>(w);
	}

	for (int round = 9; round >= 1; --round) {
		// InvShiftRows
		{
			uint8_t t[16];
			for (int r = 0; r < 4; ++r)
				for (int c = 0; c < 4; ++c)
					t[r + 4*c] = s[r + 4*((c - r + 4) & 3)];
			std::memcpy(s, t, 16);
		}
		// InvSubBytes
		for (auto &b : s) b = kInvSbox[b];
		// AddRoundKey(round)
		for (int c = 0; c < 4; ++c) {
			const uint32_t w = rk[round*4 + c];
			s[4*c + 0] ^= static_cast<uint8_t>(w >> 24);
			s[4*c + 1] ^= static_cast<uint8_t>(w >> 16);
			s[4*c + 2] ^= static_cast<uint8_t>(w >>  8);
			s[4*c + 3] ^= static_cast<uint8_t>(w);
		}
		// InvMixColumns
		for (int c = 0; c < 4; ++c) {
			uint8_t a0 = s[4*c+0], a1 = s[4*c+1], a2 = s[4*c+2], a3 = s[4*c+3];
			s[4*c+0] = aesMul(a0,14) ^ aesMul(a1,11) ^ aesMul(a2,13) ^ aesMul(a3, 9);
			s[4*c+1] = aesMul(a0, 9) ^ aesMul(a1,14) ^ aesMul(a2,11) ^ aesMul(a3,13);
			s[4*c+2] = aesMul(a0,13) ^ aesMul(a1, 9) ^ aesMul(a2,14) ^ aesMul(a3,11);
			s[4*c+3] = aesMul(a0,11) ^ aesMul(a1,13) ^ aesMul(a2, 9) ^ aesMul(a3,14);
		}
	}

	// Final round (no InvMixColumns)
	{
		uint8_t t[16];
		for (int r = 0; r < 4; ++r)
			for (int c = 0; c < 4; ++c)
				t[r + 4*c] = s[r + 4*((c - r + 4) & 3)];
		std::memcpy(s, t, 16);
	}
	for (auto &b : s) b = kInvSbox[b];
	for (int c = 0; c < 4; ++c) {
		const uint32_t w = rk[c];
		s[4*c + 0] ^= static_cast<uint8_t>(w >> 24);
		s[4*c + 1] ^= static_cast<uint8_t>(w >> 16);
		s[4*c + 2] ^= static_cast<uint8_t>(w >>  8);
		s[4*c + 3] ^= static_cast<uint8_t>(w);
	}

	std::memcpy(out, s, 16);
}

// AES-128-CBC decrypt. Input = IV (16 bytes) + ciphertext (multiple of 16).
// Returns decrypted plaintext with PKCS#7 padding removed.
static QByteArray aes128CbcDecrypt(const QByteArray &key, const QByteArray &data) {
	if (key.size() < 16 || data.size() < 32 || (data.size() % 16) != 0)
		return {};

	uint32_t rk[44];
	aes128KeyExpand(reinterpret_cast<const uint8_t *>(key.constData()), rk);

	const uint8_t *src = reinterpret_cast<const uint8_t *>(data.constData());
	const int ivLen = 16;
	const int cipherLen = data.size() - ivLen;
	const int numBlocks = cipherLen / 16;

	QByteArray plain;
	plain.resize(cipherLen);
	uint8_t *dst = reinterpret_cast<uint8_t *>(plain.data());

	const uint8_t *iv = src; // first 16 bytes are IV

	for (int b = 0; b < numBlocks; ++b) {
		const uint8_t *cipherBlock = src + ivLen + b * 16;
		uint8_t decrypted[16];
		aes128DecryptBlock(rk, cipherBlock, decrypted);

		// XOR with previous ciphertext block (or IV for first block)
		const uint8_t *xorBlock = (b == 0) ? iv : (src + ivLen + (b - 1) * 16);
		for (int i = 0; i < 16; ++i)
			dst[b * 16 + i] = decrypted[i] ^ xorBlock[i];
	}

	// Remove PKCS#7 padding
	if (cipherLen > 0) {
		uint8_t padByte = dst[cipherLen - 1];
		if (padByte >= 1 && padByte <= 16) {
			bool validPad = true;
			for (int i = 0; i < padByte && i < cipherLen; ++i) {
				if (dst[cipherLen - 1 - i] != padByte) {
					validPad = false;
					break;
				}
			}
			if (validPad) {
				plain.resize(cipherLen - padByte);
			}
		}
	}

	return plain;
}

// ===========================================================================
// RC4 cipher (for older PDF encryption and password verification)
// ===========================================================================

static QByteArray rc4Crypt(const QByteArray &key, const QByteArray &data) {
	if (key.isEmpty() || data.isEmpty()) return data;

	uint8_t S[256];
	for (int i = 0; i < 256; ++i) S[i] = static_cast<uint8_t>(i);

	const uint8_t *k = reinterpret_cast<const uint8_t *>(key.constData());
	const int klen = key.size();
	int j = 0;
	for (int i = 0; i < 256; ++i) {
		j = (j + S[i] + k[i % klen]) & 0xff;
		std::swap(S[i], S[j]);
	}

	QByteArray out;
	out.resize(data.size());
	const uint8_t *src = reinterpret_cast<const uint8_t *>(data.constData());
	uint8_t *dst = reinterpret_cast<uint8_t *>(out.data());

	int ii = 0;
	j = 0;
	for (int n = 0; n < data.size(); ++n) {
		ii = (ii + 1) & 0xff;
		j = (j + S[ii]) & 0xff;
		std::swap(S[ii], S[j]);
		dst[n] = src[n] ^ S[(S[ii] + S[j]) & 0xff];
	}

	return out;
}

// ===========================================================================
// PDF encryption support
// ===========================================================================

// Standard 32-byte password padding (PDF spec Table 3.19)
static const uint8_t kPdfPasswordPad[32] = {
	0x28, 0xBF, 0x4E, 0x5E, 0x4E, 0x75, 0x8A, 0x41,
	0x64, 0x00, 0x4E, 0x56, 0xFF, 0xFA, 0x01, 0x08,
	0x2E, 0x2E, 0x00, 0xB6, 0xD0, 0x68, 0x3E, 0x80,
	0x2F, 0x0C, 0xA9, 0xFE, 0x64, 0x53, 0x69, 0x7A
};

struct PdfEncryptInfo {
	bool encrypted = false;
	int V = 0;
	int R = 0;
	int keyLengthBytes = 5; // 40-bit default
	QByteArray O;           // 32-byte owner hash
	QByteArray U;           // 32-byte user hash
	int P = 0;              // permissions (signed)
	QByteArray fileId;      // first element of /ID array
	bool useAes = false;    // true for /CFM /AESV2
	bool encryptMetadata = true;
	QByteArray fileKey;     // computed encryption key
};

// Parse a PDF hex string starting at '<', returns the decoded bytes
static QByteArray parsePdfHexString(const char *data, int len, int startPos, int *endPos) {
	if (startPos >= len || data[startPos] != '<') {
		if (endPos) *endPos = startPos;
		return {};
	}

	int i = startPos + 1;
	QByteArray hexChars;
	while (i < len && data[i] != '>') {
		char c = data[i];
		if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))
			hexChars.append(c);
		++i;
	}
	if (i < len) ++i; // skip '>'
	if (endPos) *endPos = i;

	if (hexChars.size() % 2 != 0)
		hexChars.append('0');

	return QByteArray::fromHex(hexChars);
}

// Parse a PDF literal string starting at '(', returns the decoded bytes
static QByteArray parsePdfLiteralString(const char *data, int len, int startPos, int *endPos) {
	if (startPos >= len || data[startPos] != '(') {
		if (endPos) *endPos = startPos;
		return {};
	}

	int i = startPos + 1;
	int depth = 1;
	QByteArray result;

	while (i < len && depth > 0) {
		char c = data[i];
		if (c == '\\' && i + 1 < len) {
			++i;
			char esc = data[i];
			switch (esc) {
			case 'n': result.append('\n'); break;
			case 'r': result.append('\r'); break;
			case 't': result.append('\t'); break;
			case 'b': result.append('\b'); break;
			case 'f': result.append('\f'); break;
			case '(': result.append('('); break;
			case ')': result.append(')'); break;
			case '\\': result.append('\\'); break;
			default:
				// Octal escape: \ddd
				if (esc >= '0' && esc <= '7') {
					int val = esc - '0';
					if (i + 1 < len && data[i+1] >= '0' && data[i+1] <= '7') {
						++i;
						val = val * 8 + (data[i] - '0');
						if (i + 1 < len && data[i+1] >= '0' && data[i+1] <= '7') {
							++i;
							val = val * 8 + (data[i] - '0');
						}
					}
					result.append(static_cast<char>(val & 0xff));
				} else {
					result.append(esc); // unknown escape, keep literal
				}
				break;
			}
		} else if (c == '(') {
			++depth;
			result.append(c);
		} else if (c == ')') {
			--depth;
			if (depth > 0) result.append(c);
		} else {
			result.append(c);
		}
		++i;
	}

	if (endPos) *endPos = i;
	return result;
}

// Parse a PDF string value (hex or literal) at or after the given position
static QByteArray parsePdfStringValue(const char *data, int len, int pos, int *endPos) {
	// Skip whitespace
	while (pos < len && (data[pos] == ' ' || data[pos] == '\t' ||
						 data[pos] == '\r' || data[pos] == '\n'))
		++pos;

	if (pos >= len) {
		if (endPos) *endPos = pos;
		return {};
	}

	if (data[pos] == '<' && (pos + 1 >= len || data[pos + 1] != '<')) {
		return parsePdfHexString(data, len, pos, endPos);
	} else if (data[pos] == '(') {
		return parsePdfLiteralString(data, len, pos, endPos);
	}

	if (endPos) *endPos = pos;
	return {};
}

// Find an integer value after a PDF name key within a region
static int findPdfIntValue(const QByteArray &region, const QByteArray &name, bool *ok) {
	if (ok) *ok = false;
	int pos = region.indexOf(name);
	if (pos < 0) return 0;

	pos += name.size();
	const char *data = region.constData();
	const int len = region.size();

	// Skip whitespace
	while (pos < len && (data[pos] == ' ' || data[pos] == '\t' ||
						 data[pos] == '\r' || data[pos] == '\n'))
		++pos;

	// Parse integer (possibly negative)
	if (pos >= len) return 0;
	bool negative = false;
	if (data[pos] == '-') { negative = true; ++pos; }
	else if (data[pos] == '+') ++pos;

	int val = 0;
	bool found = false;
	while (pos < len && data[pos] >= '0' && data[pos] <= '9') {
		val = val * 10 + (data[pos] - '0');
		found = true;
		++pos;
	}

	if (ok) *ok = found;
	return negative ? -val : val;
}

// Find the dictionary region for a given object reference (N 0 obj ... >>)
static QByteArray findObjectDict(const QByteArray &pdf, int objNum) {
	QByteArray marker = QByteArray::number(objNum) + " 0 obj";
	int objPos = pdf.indexOf(marker);
	if (objPos < 0) return {};

	// Find << after "obj"
	int dictStart = pdf.indexOf("<<", objPos + marker.size());
	if (dictStart < 0 || dictStart > objPos + marker.size() + 64) return {};

	// Find matching >> (handle nesting)
	int depth = 1;
	int i = dictStart + 2;
	const char *data = pdf.constData();
	const int len = pdf.size();
	while (i < len && depth > 0) {
		if (i + 1 < len && data[i] == '<' && data[i+1] == '<') {
			++depth;
			i += 2;
		} else if (i + 1 < len && data[i] == '>' && data[i+1] == '>') {
			--depth;
			i += 2;
		} else {
			++i;
		}
	}

	return pdf.mid(dictStart, i - dictStart);
}

// Parse PDF encryption parameters from the raw PDF binary
static PdfEncryptInfo parsePdfEncryption(const QByteArray &pdf) {
	PdfEncryptInfo info;
	const char *data = pdf.constData();
	const int len = pdf.size();

	// Check if /Encrypt exists
	int encPos = pdf.indexOf("/Encrypt");
	if (encPos < 0) return info;

	info.encrypted = true;

	// Determine if /Encrypt is an indirect reference or inline
	// After "/Encrypt", skip whitespace and check if we have "N G R"
	int pos = encPos + 8;
	while (pos < len && (data[pos] == ' ' || data[pos] == '\t' ||
						 data[pos] == '\r' || data[pos] == '\n'))
		++pos;

	QByteArray encryptDict;

	if (pos < len && data[pos] >= '0' && data[pos] <= '9') {
		// Indirect reference: parse object number
		int objNum = 0;
		while (pos < len && data[pos] >= '0' && data[pos] <= '9') {
			objNum = objNum * 10 + (data[pos] - '0');
			++pos;
		}
		// Find that object's dictionary
		encryptDict = findObjectDict(pdf, objNum);
	}

	if (encryptDict.isEmpty()) {
		// Try: the /Encrypt might be inside a larger dictionary (trailer or XRef stream)
		// Search backward for << and forward for >>
		int dictStart = pdf.lastIndexOf("<<", encPos);
		if (dictStart >= 0) {
			// Use a generous region around /Encrypt
			int regionEnd = qMin(len, encPos + 2048);
			encryptDict = pdf.mid(dictStart, regionEnd - dictStart);
		}
	}

	if (encryptDict.isEmpty()) return info;

	// Parse encryption parameters from the dictionary
	bool ok;
	int V = findPdfIntValue(encryptDict, "/V", &ok);
	if (ok) info.V = V;

	int R = findPdfIntValue(encryptDict, "/R", &ok);
	if (ok) info.R = R;

	int length = findPdfIntValue(encryptDict, "/Length", &ok);
	if (ok && length > 0) info.keyLengthBytes = length / 8;
	else if (info.V >= 2) info.keyLengthBytes = 16; // 128-bit default for V>=2

	int P = findPdfIntValue(encryptDict, "/P", &ok);
	if (ok) info.P = P;

	// Parse /O and /U string values
	{
		int oPos = encryptDict.indexOf("/O");
		if (oPos >= 0) {
			int afterO = oPos + 2;
			// Skip whitespace, but make sure we don't accidentally match /ObjStm or /Order etc.
			const char *ed = encryptDict.constData();
			int edLen = encryptDict.size();
			// Check that /O is followed by whitespace or string delimiter (not alphanumeric)
			if (afterO < edLen && (ed[afterO] == ' ' || ed[afterO] == '\t' ||
								   ed[afterO] == '\r' || ed[afterO] == '\n' ||
								   ed[afterO] == '(' || ed[afterO] == '<')) {
				info.O = parsePdfStringValue(ed, edLen, afterO, nullptr);
			}
		}
	}
	{
		int uPos = encryptDict.indexOf("/U");
		if (uPos >= 0) {
			int afterU = uPos + 2;
			const char *ed = encryptDict.constData();
			int edLen = encryptDict.size();
			if (afterU < edLen && (ed[afterU] == ' ' || ed[afterU] == '\t' ||
								   ed[afterU] == '\r' || ed[afterU] == '\n' ||
								   ed[afterU] == '(' || ed[afterU] == '<')) {
				info.U = parsePdfStringValue(ed, edLen, afterU, nullptr);
			}
		}
	}

	// Check for AES mode: /CF << /StdCF << /CFM /AESV2 >> >>
	if (encryptDict.contains("/AESV2")) {
		info.useAes = true;
		info.keyLengthBytes = 16; // AES-128 always 16 bytes
	}

	// Check /EncryptMetadata
	if (encryptDict.contains("/EncryptMetadata")) {
		int emPos = encryptDict.indexOf("/EncryptMetadata");
		QByteArray after = encryptDict.mid(emPos + 16, 20).trimmed();
		if (after.startsWith("false")) {
			info.encryptMetadata = false;
		}
	}

	// Parse /ID array from the PDF (may be in trailer or XRef stream dict)
	// Search the whole PDF for /ID since it could be anywhere in the trailer area
	int idPos = pdf.indexOf("/ID");
	if (idPos >= 0) {
		int p = idPos + 3;
		// Skip whitespace
		while (p < len && (data[p] == ' ' || data[p] == '\t' ||
						   data[p] == '\r' || data[p] == '\n'))
			++p;
		// Expect '['
		if (p < len && data[p] == '[') {
			++p;
			// Skip whitespace
			while (p < len && (data[p] == ' ' || data[p] == '\t' ||
							   data[p] == '\r' || data[p] == '\n'))
				++p;
			// Parse first element (hex or literal string)
			info.fileId = parsePdfStringValue(data, len, p, nullptr);
		}
	}

	return info;
}

// Compute file encryption key (PDF spec Algorithm 2)
static QByteArray computePdfFileKey(const PdfEncryptInfo &info) {
	// Step 1: Pad empty password to 32 bytes
	QByteArray input;
	input.append(reinterpret_cast<const char *>(kPdfPasswordPad), 32);

	// Step 2: Append O value
	input.append(info.O);

	// Step 3: Append P as unsigned 32-bit LE
	uint32_t pVal = static_cast<uint32_t>(info.P);
	char pBytes[4];
	pBytes[0] = static_cast<char>(pVal & 0xff);
	pBytes[1] = static_cast<char>((pVal >> 8) & 0xff);
	pBytes[2] = static_cast<char>((pVal >> 16) & 0xff);
	pBytes[3] = static_cast<char>((pVal >> 24) & 0xff);
	input.append(pBytes, 4);

	// Step 4: Append first element of file ID
	input.append(info.fileId);

	// Step 5: If EncryptMetadata is false, append 0xFFFFFFFF
	if (!info.encryptMetadata) {
		char ff[4] = { '\xff', '\xff', '\xff', '\xff' };
		input.append(ff, 4);
	}

	// Step 6: MD5 hash
	QByteArray hash = QCryptographicHash::hash(input, QCryptographicHash::Md5);

	// Step 7: If R >= 3, iterate MD5 50 times on first keyLengthBytes
	if (info.R >= 3) {
		for (int i = 0; i < 50; ++i) {
			hash = QCryptographicHash::hash(hash.left(info.keyLengthBytes), QCryptographicHash::Md5);
		}
	}

	return hash.left(info.keyLengthBytes);
}

// Decrypt a single PDF stream given its object number
static QByteArray decryptPdfStream(const QByteArray &streamData, int objNum, int genNum,
								   const PdfEncryptInfo &info) {
	if (info.fileKey.isEmpty() || streamData.isEmpty()) return streamData;

	// Per-object key derivation
	QByteArray keyInput;
	keyInput.append(info.fileKey);

	// Append object number as 3 bytes LE
	char objBytes[3];
	objBytes[0] = static_cast<char>(objNum & 0xff);
	objBytes[1] = static_cast<char>((objNum >> 8) & 0xff);
	objBytes[2] = static_cast<char>((objNum >> 16) & 0xff);
	keyInput.append(objBytes, 3);

	// Append generation number as 2 bytes LE
	char genBytes[2];
	genBytes[0] = static_cast<char>(genNum & 0xff);
	genBytes[1] = static_cast<char>((genNum >> 8) & 0xff);
	keyInput.append(genBytes, 2);

	if (info.useAes) {
		// Append "sAlT" for AESV2
		keyInput.append("sAlT", 4);
	}

	QByteArray objKeyFull = QCryptographicHash::hash(keyInput, QCryptographicHash::Md5);
	int objKeyLen = qMin(info.keyLengthBytes + 5, 16);
	QByteArray objKey = objKeyFull.left(objKeyLen);

	if (info.useAes) {
		return aes128CbcDecrypt(objKey, streamData);
	} else {
		return rc4Crypt(objKey, streamData);
	}
}

// Find the object number for a stream at the given position.
// Searches backward from streamPos for "N G obj" pattern.
static void findObjectNumber(const QByteArray &pdf, int streamPos, int *objNum, int *genNum) {
	*objNum = 0;
	*genNum = 0;

	const char *data = pdf.constData();

	// Search backwards for "obj" keyword
	int searchStart = qMax(0, streamPos - 512);
	int objPos = -1;
	for (int i = streamPos - 1; i >= searchStart; --i) {
		if (i + 2 < pdf.size() && data[i] == 'o' && data[i+1] == 'b' && data[i+2] == 'j') {
			// Check that it's preceded by whitespace (not part of "endobj")
			if (i > 0 && (data[i-1] == ' ' || data[i-1] == '\t' ||
						  data[i-1] == '\r' || data[i-1] == '\n')) {
				// Also check it's not "endobj"
				if (i >= 3 && data[i-3] == 'e' && data[i-2] == 'n' && data[i-1] == 'd') {
					continue; // skip "endobj"
				}
				objPos = i;
				break;
			}
		}
	}

	if (objPos < 0) return;

	// Parse backwards from "obj" to find "N G" (generation and object numbers)
	int p = objPos - 1;
	// Skip whitespace before "obj"
	while (p >= searchStart && (data[p] == ' ' || data[p] == '\t' ||
								data[p] == '\r' || data[p] == '\n'))
		--p;

	// Read generation number (backwards)
	int genEnd = p + 1;
	while (p >= searchStart && data[p] >= '0' && data[p] <= '9')
		--p;
	if (p + 1 < genEnd) {
		*genNum = QByteArray(data + p + 1, genEnd - p - 1).toInt();
	}

	// Skip whitespace
	while (p >= searchStart && (data[p] == ' ' || data[p] == '\t' ||
								data[p] == '\r' || data[p] == '\n'))
		--p;

	// Read object number (backwards)
	int numEnd = p + 1;
	while (p >= searchStart && data[p] >= '0' && data[p] <= '9')
		--p;
	if (p + 1 < numEnd) {
		*objNum = QByteArray(data + p + 1, numEnd - p - 1).toInt();
	}
}

// ---------------------------------------------------------------------------
// PDF stream scanner: find all stream..endstream blocks and decompress them
// ---------------------------------------------------------------------------

static QByteArray decompressFlateDecode(const QByteArray &compressed) {
	if (compressed.isEmpty()) return {};
	// Safety: refuse to decompress huge blobs (content streams are typically small)
	if (compressed.size() > 2 * 1024 * 1024) return {};

	// qUncompress expects a 4-byte big-endian size prefix before standard zlib data.
	// We don't know the real uncompressed size, so provide a generous hint.
	// Cap the hint to avoid excessive allocation.
	const quint32 hint = qMin(quint32(qMax(qint64(compressed.size()) * 10, qint64(65536))),
							  quint32(20 * 1024 * 1024)); // 20 MB cap
	QByteArray prefixed;
	prefixed.resize(4);
	qToBigEndian(hint, prefixed.data());
	prefixed.append(compressed);
	return qUncompress(prefixed);
}

// Parse /Length value from a PDF dictionary region.
// Returns -1 if not found.
static int parseDictLength(const QByteArray &dictRegion) {
	int lp = dictRegion.indexOf("/Length");
	if (lp < 0) return -1;
	lp += 7; // skip "/Length"
	const char *d = dictRegion.constData();
	const int dLen = dictRegion.size();
	// skip whitespace
	while (lp < dLen && (d[lp] == ' ' || d[lp] == '\t' || d[lp] == '\r' || d[lp] == '\n'))
		++lp;
	if (lp >= dLen || d[lp] < '0' || d[lp] > '9') return -1;
	int val = 0;
	while (lp < dLen && d[lp] >= '0' && d[lp] <= '9') {
		val = val * 10 + (d[lp] - '0');
		++lp;
	}
	return val;
}

// Scan the PDF binary for all stream..endstream blocks.
// Check the dictionary line(s) before each stream to see if /FlateDecode is used,
// and decompress accordingly. Returns all decompressed content stream texts.
static QVector<QByteArray> extractDecompressedStreams(const QByteArray &pdf) {
	QVector<QByteArray> results;

	const char *data = pdf.constData();
	const int len = pdf.size();

	// Detect encryption
	PdfEncryptInfo encInfo = parsePdfEncryption(pdf);
	if (encInfo.encrypted) {
		encInfo.fileKey = computePdfFileKey(encInfo);
	}

	// Content streams are small (path/text operators). Skip large resource
	// streams (images, fonts, ICC profiles) that the simple heuristics below
	// might not catch.
	static constexpr int kMaxContentStreamBytes = 1024 * 1024; // 1 MB
	static constexpr int kMaxStreams = 2000;

	int pos = 0;

	while (pos < len) {
		// Find next "stream" keyword
		int streamPos = pdf.indexOf("stream", pos);
		if (streamPos < 0) break;

		// Validate: "stream" must be preceded by >> (end of dict) within
		// a reasonable distance, otherwise it's a false match in binary data.
		bool validKeyword = false;
		{
			int checkBack = qMax(0, streamPos - 32);
			for (int j = streamPos - 1; j >= checkBack; --j) {
				const char c = data[j];
				if (c == '>' && j > 0 && data[j - 1] == '>') {
					validKeyword = true;
					break;
				}
				// Allow only whitespace between >> and stream
				if (c != ' ' && c != '\t' && c != '\r' && c != '\n') break;
			}
		}
		if (!validKeyword) {
			pos = streamPos + 6;
			continue;
		}

		// The "stream" keyword must be followed by \r\n or \n (per PDF spec)
		int dataStart = streamPos + 6; // skip "stream"
		if (dataStart < len && data[dataStart] == '\r') ++dataStart;
		if (dataStart < len && data[dataStart] == '\n') ++dataStart;

		// Look backwards from "stream" to find the dictionary for this stream.
		int dictStart = qMax(0, streamPos - 512);
		QByteArray dictRegion = pdf.mid(dictStart, streamPos - dictStart);

		// Try to use /Length from dictionary for precise stream bounds.
		int declaredLength = parseDictLength(dictRegion);

		int endPos = -1;
		if (declaredLength > 0 && dataStart + declaredLength <= len) {
			// Use declared length — look for "endstream" near the expected end.
			int expectedEnd = dataStart + declaredLength;
			// Search within a small window around expected end
			int searchFrom = qMax(dataStart, expectedEnd - 4);
			int searchTo = qMin(len, expectedEnd + 32);
			int e = pdf.indexOf("endstream", searchFrom);
			if (e >= 0 && e <= searchTo) {
				endPos = e;
			}
		}
		if (endPos < 0) {
			// Fallback: scan for "endstream"
			endPos = pdf.indexOf("endstream", dataStart);
		}
		if (endPos < 0) break;

		int streamLength = endPos - dataStart;

		// Skip streams that are too large to be content streams
		if (streamLength > kMaxContentStreamBytes) {
			pos = endPos + 9;
			continue;
		}

		// Trim trailing whitespace before endstream
		int dataEnd = endPos;
		while (dataEnd > dataStart && (data[dataEnd - 1] == '\r' || data[dataEnd - 1] == '\n'))
			--dataEnd;

		QByteArray streamData = pdf.mid(dataStart, dataEnd - dataStart);

		bool isFlate = dictRegion.contains("/FlateDecode");
		bool isImage = dictRegion.contains("/Subtype /Image") || dictRegion.contains("/Subtype/Image");
		bool isFont = dictRegion.contains("/FontDescriptor") || dictRegion.contains("/FontFile");
		bool isObjStm = dictRegion.contains("/Type /ObjStm") || dictRegion.contains("/Type/ObjStm");
		bool isXRef = dictRegion.contains("/Type /XRef") || dictRegion.contains("/Type/XRef");
		bool isICC = dictRegion.contains("/N ") && dictRegion.contains("/Alternate");
		bool isMetadata = dictRegion.contains("/Type /Metadata") || dictRegion.contains("/Type/Metadata");

		// Skip non-content streams
		if (!isImage && !isFont && !isObjStm && !isXRef && !isICC && !isMetadata) {
			// Decrypt if PDF is encrypted
			if (encInfo.encrypted && !encInfo.fileKey.isEmpty()) {
				int objNum = 0, genNum = 0;
				findObjectNumber(pdf, streamPos, &objNum, &genNum);
				streamData = decryptPdfStream(streamData, objNum, genNum, encInfo);
			}

			if (isFlate) {
				QByteArray decompressed = decompressFlateDecode(streamData);
				if (!decompressed.isEmpty()) {
					results.append(decompressed);
				}
			} else {
				// Uncompressed stream — use directly
				if (!streamData.isEmpty()) {
					results.append(streamData);
				}
			}
		}

		pos = endPos + 9; // skip past "endstream"

		if (results.size() >= kMaxStreams) break;
	}

	return results;
}

// ---------------------------------------------------------------------------
// MediaBox parser: extract page dimensions from the PDF
// ---------------------------------------------------------------------------

// Parse a /MediaBox or /CropBox array like [0 0 612 792] and return
// the rectangle.  Returns a null QRectF when not found.
static QRectF parsePdfPageBox(const QByteArray &pdf, const char *key) {
	int idx = pdf.indexOf(key);
	if (idx < 0) return {};
	idx += int(strlen(key));
	const char *d = pdf.constData();
	const int len = pdf.size();
	// skip whitespace
	while (idx < len && (d[idx] == ' ' || d[idx] == '\t' || d[idx] == '\r' || d[idx] == '\n'))
		++idx;
	if (idx >= len || d[idx] != '[') return {};
	++idx; // skip '['
	// parse up to 4 numbers
	double vals[4] = {0, 0, 0, 0};
	int nv = 0;
	while (idx < len && nv < 4) {
		while (idx < len && (d[idx] == ' ' || d[idx] == '\t' || d[idx] == '\r' || d[idx] == '\n'))
			++idx;
		if (idx >= len || d[idx] == ']') break;
		int start = idx;
		if (d[idx] == '-' || d[idx] == '+') ++idx;
		bool hasDot = false;
		while (idx < len && ((d[idx] >= '0' && d[idx] <= '9') || (d[idx] == '.' && !hasDot))) {
			if (d[idx] == '.') hasDot = true;
			++idx;
		}
		if (idx > start) {
			bool ok;
			double v = QByteArray(d + start, idx - start).toDouble(&ok);
			if (ok) vals[nv++] = v;
		}
	}
	if (nv < 4) return {};
	// vals = [llx, lly, urx, ury]
	return QRectF(vals[0], vals[1], vals[2] - vals[0], vals[3] - vals[1]);
}

// ---------------------------------------------------------------------------
// PDF content stream tokenizer: proper stack-based operator parsing
// ---------------------------------------------------------------------------

struct GfxState {
	QTransform ctm;
};

static QVector<QPainterPath> tokenizeContentStreams(const QVector<QByteArray> &streams,
                                                    bool flipY, double pageHeight) {
	QVector<QPainterPath> paths;
	QVector<double> stack;
	QStack<GfxState> stateStack;
	GfxState currentState;
	QPainterPath currentPath;
	bool hasPath = false;

	auto popN = [&](int n) -> QVector<double> {
		QVector<double> vals;
		if (stack.size() >= n) {
			vals = stack.mid(stack.size() - n, n);
			stack.resize(stack.size() - n);
		}
		return vals;
	};

	auto finalizePath = [&]() {
		if (hasPath && !currentPath.isEmpty()) {
			paths.append(currentPath);
		}
		currentPath = QPainterPath();
		hasPath = false;
	};

	auto transformPoint = [&](double x, double y) -> QPointF {
		// Apply CTM first (local coords → page coords), then flip Y
		QPointF pt = currentState.ctm.map(QPointF(x, y));
		if (flipY) pt.setY(pageHeight - pt.y());
		return pt;
	};

	// Per PDF spec, a page's content stream array is treated as one
	// concatenated stream.  Merge them so graphics state (CTM, q/Q)
	// carries across stream boundaries correctly.
	QByteArray allBytes;
	for (const auto &s : streams) {
		allBytes.append(s);
		allBytes.append('\n');
	}

	{
		// Parse tokens from the concatenated content stream
		const char *data = allBytes.constData();
		const int len = allBytes.size();
		int i = 0;

		while (i < len) {
			// Skip whitespace
			while (i < len && (data[i] == ' ' || data[i] == '\t' ||
							   data[i] == '\r' || data[i] == '\n'))
				++i;
			if (i >= len) break;

			// Skip comments
			if (data[i] == '%') {
				while (i < len && data[i] != '\n' && data[i] != '\r') ++i;
				continue;
			}

			// Skip string literals (parenthesized strings)
			if (data[i] == '(') {
				int depth = 1;
				++i;
				while (i < len && depth > 0) {
					if (data[i] == '\\') { ++i; ++i; continue; }
					if (data[i] == '(') ++depth;
					if (data[i] == ')') --depth;
					++i;
				}
				stack.clear(); // strings aren't numbers, clear stack
				continue;
			}

			// Skip hex strings
			if (data[i] == '<' && (i + 1 >= len || data[i + 1] != '<')) {
				++i;
				while (i < len && data[i] != '>') ++i;
				if (i < len) ++i;
				stack.clear();
				continue;
			}

			// Skip dictionary markers << and >>
			if (i + 1 < len && data[i] == '<' && data[i + 1] == '<') {
				i += 2;
				continue;
			}
			if (i + 1 < len && data[i] == '>' && data[i + 1] == '>') {
				i += 2;
				continue;
			}

			// Skip arrays
			if (data[i] == '[' || data[i] == ']') {
				++i;
				continue;
			}

			// Skip names (e.g. /DeviceRGB)
			if (data[i] == '/') {
				++i;
				while (i < len && data[i] != ' ' && data[i] != '\t' &&
					   data[i] != '\r' && data[i] != '\n' &&
					   data[i] != '/' && data[i] != '[' && data[i] != ']' &&
					   data[i] != '(' && data[i] != '<' && data[i] != '>')
					++i;
				continue;
			}

			// Try to parse a number
			if (data[i] == '-' || data[i] == '+' || data[i] == '.' ||
				(data[i] >= '0' && data[i] <= '9')) {
				int start = i;
				if (data[i] == '-' || data[i] == '+') ++i;
				bool hasDot = false;
				while (i < len && ((data[i] >= '0' && data[i] <= '9') ||
								   (data[i] == '.' && !hasDot))) {
					if (data[i] == '.') hasDot = true;
					++i;
				}
				QByteArray numStr = allBytes.mid(start, i - start);
				bool ok;
				double val = numStr.toDouble(&ok);
				if (ok) {
					stack.append(val);
				}
				continue;
			}

			// Must be an operator (alphabetic token)
			int start = i;
			while (i < len && data[i] != ' ' && data[i] != '\t' &&
				   data[i] != '\r' && data[i] != '\n' &&
				   data[i] != '/' && data[i] != '[' && data[i] != ']' &&
				   data[i] != '(' && data[i] != '<' && data[i] != '>' &&
				   data[i] != '%')
				++i;
			QByteArray op = allBytes.mid(start, i - start);

			// --- Path construction operators ---
			if (op == "m") {
				auto args = popN(2);
				if (args.size() == 2) {
					QPointF pt = transformPoint(args[0], args[1]);
					currentPath.moveTo(pt);
					hasPath = true;
				}
			}
			else if (op == "l") {
				auto args = popN(2);
				if (args.size() == 2) {
					QPointF pt = transformPoint(args[0], args[1]);
					currentPath.lineTo(pt);
				}
			}
			else if (op == "c") {
				auto args = popN(6);
				if (args.size() == 6) {
					QPointF c1 = transformPoint(args[0], args[1]);
					QPointF c2 = transformPoint(args[2], args[3]);
					QPointF ep = transformPoint(args[4], args[5]);
					currentPath.cubicTo(c1, c2, ep);
				}
			}
			else if (op == "v") {
				// curveto with current point as first control point
				auto args = popN(4);
				if (args.size() == 4) {
					QPointF cp = currentPath.currentPosition();
					QPointF c2 = transformPoint(args[0], args[1]);
					QPointF ep = transformPoint(args[2], args[3]);
					currentPath.cubicTo(cp, c2, ep);
				}
			}
			else if (op == "y") {
				// curveto with endpoint as second control point
				auto args = popN(4);
				if (args.size() == 4) {
					QPointF c1 = transformPoint(args[0], args[1]);
					QPointF ep = transformPoint(args[2], args[3]);
					currentPath.cubicTo(c1, ep, ep);
				}
			}
			else if (op == "h") {
				currentPath.closeSubpath();
			}
			else if (op == "re") {
				auto args = popN(4);
				if (args.size() == 4) {
					double x = args[0], y = args[1], w = args[2], h = args[3];
					QPointF p1 = transformPoint(x, y);
					QPointF p2 = transformPoint(x + w, y);
					QPointF p3 = transformPoint(x + w, y + h);
					QPointF p4 = transformPoint(x, y + h);
					currentPath.moveTo(p1);
					currentPath.lineTo(p2);
					currentPath.lineTo(p3);
					currentPath.lineTo(p4);
					currentPath.closeSubpath();
					hasPath = true;
				}
			}
			// --- Path painting operators ---
			else if (op == "S") {
				finalizePath();
			}
			else if (op == "s") {
				currentPath.closeSubpath();
				finalizePath();
			}
			else if (op == "f" || op == "F" || op == "f*") {
				finalizePath();
			}
			else if (op == "B" || op == "B*" || op == "b" || op == "b*") {
				finalizePath();
			}
			else if (op == "n") {
				// No-op path discard — but still keep it, user may want clipping paths
				finalizePath();
			}
			// --- Graphics state ---
			else if (op == "q") {
				stateStack.push(currentState);
			}
			else if (op == "Q") {
				if (!stateStack.isEmpty()) {
					currentState = stateStack.pop();
				}
			}
			else if (op == "cm") {
				auto args = popN(6);
				if (args.size() == 6) {
					// PDF matrix: [a b c d e f]
					// Maps to QTransform(a, b, c, d, e, f)
					QTransform cm(args[0], args[1], args[2], args[3], args[4], args[5]);
					currentState.ctm = cm * currentState.ctm;
				}
			}
			// --- Skip all other operators (color, text, etc.) ---
			else {
				// Unknown operator — just consume it, clear stack
				stack.clear();
				continue;
			}

			// Clear stack after each operator (PDF is postfix — operands consumed per operator)
			stack.clear();
		}

		// Finalize any open path at end of stream
		finalizePath();
	}

	return paths;
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

ParseResult tryParsePdfDocument(const QByteArray &pdfBytes, const GcodeSettings &defaults, const PdfImportOptions &options) {
	Q_UNUSED(defaults);
	ParseResult result;
	result.doc.reset();

	if (pdfBytes.isEmpty()) {
		result.reason = "PDF file is empty";
		return result;
	}

	if (!pdfBytes.startsWith("%PDF")) {
		result.reason = "Not a valid PDF file (missing PDF header)";
		return result;
	}

	try {
		// Step 1: Extract and decompress all content streams
		auto streams = extractDecompressedStreams(pdfBytes);

		// Step 1b: Parse page dimensions from MediaBox/CropBox
		// CropBox takes priority over MediaBox per PDF spec.
		QRectF pageBox = parsePdfPageBox(pdfBytes, "/CropBox");
		if (pageBox.isNull())
			pageBox = parsePdfPageBox(pdfBytes, "/MediaBox");
		// Default to US Letter (612 x 792 points) if not found
		const double pageHeight = pageBox.isNull() ? 792.0 : pageBox.height();

		// Step 2: Parse content streams with proper tokenizer
		auto paths = tokenizeContentStreams(streams, options.flipY, pageHeight);

		if (paths.isEmpty()) {
			result.reason = "No vector paths found in PDF.";
			return result;
		}

		// Step 3: Convert paths to SvgDocument
		auto doc = std::make_optional<SvgDocument>();

		// Set document dimensions from page box (in PDF points, scaled by unitScale)
		{
			double w = pageBox.isNull() ? 612.0 : pageBox.width();
			double h = pageBox.isNull() ? 792.0 : pageBox.height();
			if (options.unitScale != 1.0) {
				w *= options.unitScale;
				h *= options.unitScale;
			}
			doc->width = QString::number(w, 'f', 2);
			doc->height = QString::number(h, 'f', 2);
			doc->viewBox = QStringLiteral("0 0 %1 %2").arg(w, 0, 'f', 2).arg(h, 0, 'f', 2);
		}

		SvgLayer layer;
		layer.name = "PDF Import";
		layer.color = QColor(0, 0, 0);
		doc->layers.push_back(layer);

		for (const auto &path : paths) {
			if (path.isEmpty()) continue;

			SvgShape shape;
			shape.type = SvgShapeType::Path;
			shape.path = path;
			shape.layerIndex = 0;
			shape.outputEnabled = true;
			shape.style.fillNone = true;
			shape.style.stroke = QColor(0, 0, 0);
			shape.style.strokeWidth = 1.0;

			// Apply unit scaling (PDF default unit is 1/72 inch = 0.3528 mm)
			if (options.unitScale != 1.0) {
				QTransform scale;
				scale.scale(options.unitScale, options.unitScale);
				shape.path = scale.map(shape.path);
			}

			doc->shapes.push_back(shape);
		}

		result.doc = doc;
		result.reason = QString("PDF imported (%1 paths extracted)").arg(paths.size());
		return result;

	} catch (const std::exception &e) {
		result.reason = QString("PDF parsing error: %1").arg(QString::fromStdString(std::string(e.what())));
		return result;
	}
}

} // namespace laserapp
