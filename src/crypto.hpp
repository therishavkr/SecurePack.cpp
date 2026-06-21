#pragma once
#include <cstdint>
#include <string>
#include <vector>

// AES-128-CBC encryption via Windows BCrypt (CNG).
//
// Layout of the encrypted blob:
//   [iv]    16 bytes  random IV (prepended, not encrypted)
//   [salt]  16 bytes  random PBKDF2 salt (appended after ciphertext)
//   [ct]    variable  AES-128-CBC ciphertext (PKCS#7 padded)
//
// Key derivation: PBKDF2-HMAC-SHA256, 100 000 iterations, 16-byte key.

// Encrypt `plaintext` with `password`. Returns the full encrypted blob.
// Throws std::runtime_error on failure.
std::vector<uint8_t> crypto_encrypt(const std::vector<uint8_t>& plaintext,
                                    const std::string& password);

// Decrypt a blob produced by crypto_encrypt().
// Throws std::runtime_error on failure or if the blob is malformed.
std::vector<uint8_t> crypto_decrypt(const std::vector<uint8_t>& blob,
                                    const std::string& password);
