// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QByteArray>
#include <QString>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QEventLoop>
#include <QUrl>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <array>
#include <cstdint>

// Fetch encrypted material parameter tree from EasySet API
QByteArray easySetFetchMaterialParaTreeEncrypted(int materialParaId, QString *error);

// Minimal AES-128 + CFB-128 decrypt (OpenSSL-compatible). This avoids Windows CNG
// provider quirks around CFB feedback size which can cause BCryptDecrypt to fail.
namespace easyset_crypto {
	extern const std::array<uint8_t, 256> kSbox;

	uint8_t xtime(uint8_t x);
	uint8_t mul(uint8_t a, uint8_t b);

	struct Aes128 {
		std::array<uint32_t, 44> rk{};
		static uint32_t subWord(uint32_t w);
		static uint32_t rotWord(uint32_t w);
		explicit Aes128(const uint8_t key[16]);
		void encryptBlock(const uint8_t in[16], uint8_t out[16]) const;
	};

	void aes128CfbDecrypt(const uint8_t key[16], const uint8_t ivIn[16], const uint8_t *cipher, size_t len, uint8_t *plain);
}

// Decrypt AES-128 CFB mode with given key and IV
bool easySetDecryptAes128Cfb(const QByteArray &key16, const QByteArray &iv16, const QByteArray &ciphertext,
					 QByteArray *plaintextOut, QString *error);

// Decrypt EasySet HTTP response body to JSON bytes
bool easySetDecryptResponseToJsonBytes(const QByteArray &httpBody, QByteArray *jsonBytesOut, QString *error);
