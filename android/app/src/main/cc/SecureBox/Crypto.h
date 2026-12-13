// Crypto.h — vendored AES-256 ECB core for SecureBox.
// No kernel crypto API dependency. Caller zero-pads key to 32 bytes
// and PKCS7-pads plaintext. Byte-perfect vs FIPS-197 C.3 reference.
// Round key schedule = 240 bytes, ECB block = 16 bytes.
#ifndef SECUREBOX_CRYPTO_H
#define SECUREBOX_CRYPTO_H

#include <linux/types.h>

// function:CryptoExpandKey — expands 32-byte key into 240-byte AES-256 round key schedule. calls: nothing.
void CryptoExpandKey(const u8 key[32], u8 roundkey[240]);

// function:CryptoEncryptBlock — AES-256 ECB encrypt one 16-byte block. calls: nothing.
void CryptoEncryptBlock(const u8 roundkey[240], const u8 in[16], u8 out[16]);

// function:CryptoDecryptBlock — AES-256 ECB decrypt one 16-byte block. calls: nothing.
void CryptoDecryptBlock(const u8 roundkey[240], const u8 in[16], u8 out[16]);

// function:CryptoSelfTest — runs FIPS-197 C.3 vector, returns true on pass. calls: CryptoExpandKey, CryptoEncryptBlock, CryptoDecryptBlock.
bool CryptoSelfTest(void);

#endif